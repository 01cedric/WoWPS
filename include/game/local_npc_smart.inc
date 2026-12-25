    // Included inside Impl, after local_npc_spell_impact.inc. The SmartAI
    // script runtime of the generated family (SmartScript / SmartAI at the
    // pin): per-row timers, event dispatch, targets, actions, links, phases,
    // timed action lists, and the creature's own cast state machine.
    std::function<bool(const LocalRealmPlayer&,const LocalRealmNpc&)> canAttackFn;
    bool npcCanAttack(const LocalRealmPlayer& p,const LocalRealmNpc& n){return canAttackFn?canAttackFn(p,n):false;}
    // 2.65: the faction test alone (Unit::IsHostileTo), for a trigger, which is
    // never attackable (NOT_SELECTABLE) yet still sees hostile units.
    std::function<bool(const LocalRealmPlayer&,const LocalRealmNpc&)> factionHostileFn;
    // 2.47: g is a static world gameobject target (SMART_TARGET_CLOSEST_GAMEOBJECT);
    // no existing consumer reads it, so every unit-only action (checking p/m
    // alone) silently skips a gameobject-only entry rather than mishandling it.
    struct SmartUnit { LocalRealmPlayer* p=nullptr; LocalRealmNpc* m=nullptr; const LocalGameObject* g=nullptr; uint64_t transientGuid=0; uint64_t guid() const {return p?p->guid:m?m->guid:transientGuid;} };
    std::deque<LocalGameObject> smartTransientAdapters; // 4.1160 the summoned objects a closest-object target found
    int64_t smartOwner(const LocalRealmNpc& n) const {
        const bool guidScripted=n.spawnId&&std::binary_search(content->creatureGuidScripts.begin(),content->creatureGuidScripts.end(),n.spawnId);
        return localNpcSmartOwner(n.smartScriptEntry?n.smartScriptEntry:n.entry,n.spawnId,guidScripted);
    }
    mutable LocalSmartCache<LocalNpcSmartRange> smartCache;
    LocalNpcSmartRange smartRows(const LocalRealmNpc& n) const {
        return smartCache.rows(smartOwner(n),localNpcSmartRows);
    }
    /// Whole-owner admission: a row whose spell the client decoder refused
    /// leaves the entire script without SmartAI actions rather than half of it.
    /// 4.1123 a creature casting a class spell id casts its own reading of it (kLocalNpcClassVariantBit | id).
    const LocalSpellDefinition* npcResolveSpell(uint32_t id) const {
        const auto* d=content->spell(id);
        if(d&&!d->npcOnly&&id&&!(id&kLocalNpcClassVariantBit))if(const auto* v=content->spell(kLocalNpcClassVariantBit|id))return v;
        return d;
    }
    bool npcSpellUsable(const LocalSpellDefinition* candidate,unsigned depth=0) const {
        // An invalid cyclic stack-blast chain must fail admission, not recurse forever.
        if(depth>8)return false;
        if(!candidate||!candidate->unsupportedReason.empty()||!candidate->clientSpell||!candidate->npcOnly)return false;
        if(candidate->sourceDamageClass>3)return false;
        if(depth==0&&(candidate->npcTargetShape==7||candidate->npcTargetShape==8||candidate->npcTargetShape==9))return false; // 4.1361 self harm // 3.14: harm on allies, 3.15: the target's own cast at itself - only a character's periodic trigger
        // P14 a triggered buff's stack blast (Overcharge 64379 -> 64217 -> 64219): one level further, triggering nothing.
        if(depth>=1&&candidate->npcStackBlastSpellId&&!npcSpellUsable(content->spell(candidate->npcStackBlastSpellId),depth+1))return false;
        if(depth==0) {
            if(candidate->npcTriggerSpellId&&!npcSpellUsable(content->spell(candidate->npcTriggerSpellId),1))return false;
            if(candidate->npcTriggerSpellId2&&!npcSpellUsable(content->spell(candidate->npcTriggerSpellId2),1))return false; // 3.30
            if(candidate->npcTriggerSpellId3&&!npcSpellUsable(content->spell(candidate->npcTriggerSpellId3),1))return false; // F4r3
            if(candidate->npcPeriodicTriggerSpellId2&&!npcSpellUsable(content->spell(candidate->npcPeriodicTriggerSpellId2),1))return false; // 4.1454
            if(candidate->npcDamageHealSpellId&&!npcSpellUsable(content->spell(candidate->npcDamageHealSpellId),1))return false;
            for(const uint32_t id:candidate->npcSelfCastSpells)if(id&&!npcSpellUsable(content->spell(id),1))return false; // 4.1454
            if(candidate->npcPeriodicTriggerSpellId&&!npcSpellUsable(content->spell(candidate->npcPeriodicTriggerSpellId),1))return false;
            if(candidate->npcPlayerProcTriggerSpellId&&!npcSpellUsable(content->spell(candidate->npcPlayerProcTriggerSpellId),1))return false; // 3.15
            // 2.41: the spell a FORCE_CAST makes the target cast on itself.
            if(candidate->npcForceCastSpellId&&!npcSpellUsable(content->spell(candidate->npcForceCastSpellId),1))return false;
            // 2.92: the area a destination trigger casts.
            if(candidate->npcDestTriggerSpellId&&!npcSpellUsable(content->spell(candidate->npcDestTriggerSpellId),1))return false;
            // P14 the stack blast of a creature's own buff (Overcharge 64217 -> 64219).
            if(candidate->npcStackBlastSpellId&&!npcSpellUsable(content->spell(candidate->npcStackBlastSpellId),1))return false;
            // 3.05: the spell a linked aura casts.
            if(candidate->npcLinkedSpellId&&!npcSpellUsable(content->spell(candidate->npcLinkedSpellId),1))return false;
        }
        // one nested level: a creature self periodic trigger aura's tick may cast another self periodic trigger buff
        // (positive, TARGET_UNIT_CASTER) on the creature, whose own triggered spell triggers nothing further (Seething Flames 56620
        // -> 56647 -> 56657; the generator's NESTED_SELF_PERIODIC).
        else if(depth==1&&candidate->npcPeriodicTriggerSpellId&&candidate->npcPositive&&candidate->npcTargetShape==1&&!candidate->npcTriggerSpellId&&
                !candidate->npcTriggerSpellId2&&!candidate->npcTriggerSpellId3&&!candidate->npcPeriodicTriggerSpellId2&&!candidate->npcLinkedSpellId&&!candidate->npcPlayerProcTriggerSpellId&&
                !candidate->npcDestTriggerSpellId) {
            if(!npcSpellUsable(content->spell(candidate->npcPeriodicTriggerSpellId),2))return false;
        }
        // P14 a creature proc's trigger (cast at depth 1): a hostile periodic trigger aura on the character whose ticks are the
        // character's own cast at its allies (shape 7), triggering nothing further - Bronze Brood Power 22286 -> 22291 -> 22311
        // (the generator's proc_periodic).
        else if(depth==1&&candidate->npcPeriodicTriggerSpellId&&!candidate->npcPositive&&candidate->npcTargetShape==0&&!candidate->npcTriggerSpellId&&
                !candidate->npcTriggerSpellId2&&!candidate->npcTriggerSpellId3&&!candidate->npcPeriodicTriggerSpellId2&&!candidate->npcLinkedSpellId&&!candidate->npcPlayerProcTriggerSpellId&&
                !candidate->npcDestTriggerSpellId) {
            const auto* ticked=content->spell(candidate->npcPeriodicTriggerSpellId);
            if(!ticked||ticked->npcTargetShape!=7||!npcSpellUsable(ticked,2))return false;
        }
        else if(candidate->npcTriggerSpellId||candidate->npcTriggerSpellId2||candidate->npcTriggerSpellId3||candidate->npcPeriodicTriggerSpellId||candidate->npcLinkedSpellId||candidate->npcPlayerProcTriggerSpellId)return false;
        // a triggered spell's point trigger (one level: a periodic tick's TRIGGER_MISSILE at a point beside the caster) casts
        // an area that triggers nothing further; any other destination trigger stays refused below the top level.
        else if(candidate->npcDestTriggerSpellId&&(depth>1||!candidate->npcDestTriggerDest||!npcSpellUsable(content->spell(candidate->npcDestTriggerSpellId),2)))return false;
        return true;
    }
    bool smartRowsUsable(const LocalRealmNpc& n) const {
        return smartCache.usable(smartOwner(n),localNpcSmartRows,
            [this](LocalNpcSmartRange rows){return smartRowsAdmitted(rows);});
    }
    bool smartRowsAdmitted(LocalNpcSmartRange rows) const {
        const size_t count=size_t(rows.second-rows.first);
        if(!count||count>kLocalMaxNpcSpellProfilesPerEntry)return false;
        const auto listUsable=[&](uint32_t id){
            const auto list=localNpcSmartList(id);
            if(list.first==list.second||size_t(list.second-list.first)>kLocalMaxNpcSmartListRows)return false;
            for(const auto* l=list.first;l!=list.second;++l)if((l->casts()||l->action==kLocalSmartActionInvokerCast)&&!localNpcInertCast(l->owner,l->row)&&!npcSpellUsable(npcResolveSpell(l->spellId())))return false;
            return true;
        };
        for(const auto* r=rows.first;r!=rows.second;++r) {
            if((r->casts()||r->action==kLocalSmartActionInvokerCast)&&!localNpcInertCast(r->owner,r->row)&&!npcSpellUsable(npcResolveSpell(r->spellId())))return false;
            if(r->action==kLocalSmartActionTimedList&&!listUsable(r->a1))return false;
            if(r->action==kLocalSmartActionCallRandomTimedList){const uint32_t ids[6]={r->a1,r->a2,r->a3,r->a4,r->a5,r->a6};for(auto id:ids)if(id&&!listUsable(id))return false;}
            if(r->action==kLocalSmartActionCallRandomRangeTimedList){if(r->a2<r->a1||r->a2-r->a1>24)return false;for(uint32_t id=r->a1;id<=r->a2;++id)if(!listUsable(id))return false;}
        }
        return true;
    }
    uint32_t& smartTimer(LocalRealmNpc& n,size_t i){return i?n.npcSpellExtraTimers[i-1]:n.npcSpellTimerMs;}
    static bool smartTimedEvent(uint32_t event) {
        switch(event){case kLocalSmartEventUpdate:case kLocalSmartEventUpdateIc:case kLocalSmartEventUpdateOoc:case kLocalSmartEventRange:
            case kLocalSmartEventAreaRange:case kLocalSmartEventAreaCasting:case kLocalSmartEventFriendlyHealthPct:case kLocalSmartEventIsInMeleeRange:return true;default:return false;}
    }
    uint32_t smartRoll(uint32_t lo,uint32_t hi){return lo>=hi?lo:lo+meleeRoll(hi-lo);}
    /// SmartScript::InitTimer: the initial timer of the timed events
    /// (IS_BEHIND_TARGET rolls its min/max too, NEAR_PLAYERS its firstTimer).
    uint32_t smartInitialTimer(const LocalNpcSpellProfile& r) {
        if(smartTimedEvent(r.event)||r.event==kLocalSmartEventIsBehindTarget)return smartRoll(r.p1,r.p2);
        if(r.event==kLocalSmartEventNearPlayers||r.event==kLocalSmartEventNearPlayersNegation)return r.p3;
        if(r.event==kLocalSmartEventDistanceCreature||r.event==kLocalSmartEventDistanceGameObject)return r.p4; // RecalcTimer(repeat, repeat)
        if(r.event==kLocalSmartEventNearUnit||r.event==kLocalSmartEventNearUnitNegation)return r.p5; // 4.1145 RecalcTimer(timer, timer)
        return 0;
    }
    /// SmartScript::OnReset (reset=true) / FillScript+InitTimer at creation:
    /// timers re-armed, runOnce cleared except DONT_RESET rows, phase 0.
    void smartInit(LocalRealmNpc& n,bool reset) {
        const auto rows=smartRows(n);const size_t count=size_t(rows.second-rows.first);
        if(n.npcSpellExtraTimers.size()+1<count)n.npcSpellExtraTimers.resize(count?count-1:0,0);
        if(!n.npcSpellTimerInitialized||!reset){n.npcSpellDoneMask.clear();n.smartPhase=0;n.smartPhaseResetDisabled=false;n.smartCounters.clear();n.smartStoredTargets.clear();n.smartTimedEvents.clear();n.smartData.clear();}
        else {
            LocalSmartRowMask keep{};size_t i=0; // 4.1726
            for(const auto* r=rows.first;r!=rows.second;++r,++i)if(r->dontReset())keep.set(i); // 4.1726
            n.npcSpellDoneMask.keep(keep);
            // SET_EVENT_FLAG_RESET(0) keeps the phase across OnReset (AllowPhaseReset).
            if(!n.smartPhaseResetDisabled)n.smartPhase=0;
        }
        size_t i=0;
        for(const auto* r=rows.first;r!=rows.second;++r,++i)if(!(reset&&r->dontReset()))smartTimer(n,i)=smartInitialTimer(*r);
        n.npcSpellTimerInitialized=true;n.smartInvoker=0;
        n.smartListId=0;n.smartListIndex=0;n.smartListTimer=0;
    }
    /// SmartAI::InitializeAI (SmartScript::OnInitialize: the timers, the AI_INIT
    /// and JUST_CREATED rows) and the creature's first JustRespawned
    /// (JustReachedHome -> OnReset: the RESET rows; then the RESPAWN rows).
    void smartEnsureInit(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
        if(n.npcSpellTimerInitialized||n.scriptActorId||!smartRowsUsable(n))return;
        smartInit(n,false);smartInitRangeMode(n);
        LOG_DEBUG("[LOCAL_SMART] init npc=",n.guid," entry=",n.entry," spawn=",n.spawnId," summon=",unsigned(n.npcSummonType));
        smartFireEvents(n,kLocalSmartEventAiInit,0,players);smartFireEvents(n,kLocalSmartEventJustCreated,0,players);
        smartFireEvents(n,kLocalSmartEventReset,0,players);smartFireEvents(n,kLocalSmartEventRespawn,0,players);
    }
    /// SmartAI::InitializeAI's range mode: a MAIN_SPELL row, else the first
    /// COMBAT_MOVE cast of a hostile spell reaching beyond 5 yd.
    void smartInitRangeMode(LocalRealmNpc& n) {
        n.npcRangeInit=true;n.npcRangeMode=false;n.npcAttackDistance=0;
        const auto rows=smartRows(n);
        const auto choose=[&](uint32_t flag){
            for(const auto* r=rows.first;r!=rows.second;++r)if(r->casts()&&(r->castFlags()&flag)) {
                const auto* main=npcResolveSpell(r->spellId());
                if(!main||main->npcPositive)continue;
                if(main->range>5.f){n.npcRangeMode=true;n.npcAttackDistance=main->range-5.f;}
                return true;
            }
            return false;
        };
        if(!choose(kLocalSmartCastMainSpell))choose(kLocalSmartCastCombatMove);
    }
    bool smartInPhase(const LocalRealmNpc& n,uint32_t mask) const { return !mask||(n.smartPhase&&((1u<<(n.smartPhase-1))&mask)); }
    /// 4.1049 SmartScript::FillScript: a row with difficulty flags loads only in its spawn mode ((1 << (mode + 1)) & flags).
    static bool smartInDifficulty(const LocalRealmNpc& n,const LocalNpcSpellProfile& r) {
        // P14 f7 a mixed-map owner's row (kLocalSmartFlagDungeonOnly) is one SmartScript::FillScript loads only where the map IsDungeon().
        if((r.flags&kLocalSmartFlagDungeonOnly)&&!localInstanceMapRule(n.mapId))return false;
        return !(r.flags&0x1eu)||(r.flags&(1u<<(n.spawnMode+1u)));
    }
    void smartSetPhase(LocalRealmNpc& n,uint32_t phase){n.smartPhase=uint8_t(std::min<uint32_t>(phase,12));}
    /// Aura count of a spell on the creature (Unit::GetAuraCount): its buffs
    /// and the player-applied auras the authority tracks.
    uint32_t npcAuraCount(const LocalRealmNpc& n,uint32_t spellId) const {
        uint32_t count=0;
        // Vehicle::InstallAccessory boards an accessory by casting VEHICLE_SPELL_RIDE_HARDCODED (46598): the rider
        // holds it while it sits in its seat (a HAS_AURA row of the 7th Legion Siege Engineer reads it).
        if(spellId==46598u&&vehicleRiderOf(n.guid))++count;
        for(const auto& b:n.npcBuffs)if(localDisplaySpellId(b.spellId)==localDisplaySpellId(spellId)&&(b.remainingMs||b.indefinite))count+=std::max<uint16_t>(1,b.stacks);
        for(const auto& a:n.snares)if(a.spellId==spellId&&a.remainingMs)++count;
        for(const auto& a:n.controls)if(a.spellId==spellId&&a.remainingMs)++count;
        for(const auto& a:n.damageAuras)if(a.spellId==spellId)++count;
        return count;
    }
    bool npcBuffPresent(const LocalRealmNpc& n,uint32_t spellId) const {return npcAuraCount(n,spellId)>0;}
    /// Unit::HasAura on a player: its own stat auras and the creature auras it carries.
    bool playerAuraPresent(const LocalRealmPlayer& p,uint32_t spellId) const {
        for(const auto& a:p.statAuras)if(a.spellId==spellId&&a.remainingMs)return true;
        // P14 the rider's own part of its ride spell (Echoes from the Past 61623's PHASE at TARGET_UNIT_CASTER beside the
        // CONTROL_VEHICLE at the vehicle): Unit::HasAura holds while the character sits in the hull that spell rides.
        if(p.vehicleGuid&&spellId)for(const auto& hull:npcs)if(hull.guid==p.vehicleGuid){if(!hull.dead&&vehicleRideSpell(hull)==spellId)return true;break;}
        return npcDebuffPresent(p.guid,spellId);
    }
    // ------------------------------------------------------------- 2.37 state
    /// UNIT_FIELD_FLAGS the creature carries: the template's until the script
    /// touched them (SET/REMOVE_UNIT_FLAG), then the script's copy.
    uint32_t npcRawUnitFlags(const LocalRealmNpc& n) const {
        if(n.npcUnitFlagsOverride)return n.npcUnitFlags;
        const auto* def=content->npc(n.entry);return def?def->unitFlags:0u;
    }
    /// The effective UNIT_FIELD_FLAGS: the template's or the script's, plus
    /// the stun / root a creature applied to itself (2.39: Unit::SetControlled
    /// sets UNIT_FLAG_STUNNED; a root holds it where it stands).
    uint32_t npcUnitFlags(const LocalRealmNpc& n) const {
        uint32_t flags=npcRawUnitFlags(n);
        for(const auto& b:n.npcBuffs)if(b.selfControl&&(b.remainingMs||b.indefinite))
            flags|=b.selfControl==1?kLocalUnitFlagStunned:b.selfControl==3?(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc):b.selfControl==4?kLocalUnitFlagSilenced:b.selfControl==5?0u:
                b.selfControl==6?(kLocalUnitFlagImmuneToPc|kLocalUnitFlagNotSelectable):b.selfControl==7?(kLocalUnitFlagImmuneToPc|kLocalUnitFlagStunned):
                kLocalUnitFlagDisableMove; // 4.1113 stoned; 4.1128 silenced; 4.1368 ICC stoneform; P14 7: the force shield 43874
        return flags;
    }
    /// 2.65: Creature::IsTrigger of the creature's current entry.
    bool npcTrigger(const LocalRealmNpc& n) const {
        const auto* d=content?content->npc(n.entry):nullptr;return d&&d->trigger;
    }
    bool npcInvisible(const LocalRealmNpc& n) const {
        // an addon's permanent invisibility leaves the creature engaging (CanDetectInvisibilityOf's
        // isPermInvisibleCreature); who sees it is npcInvisibleTo's.
        for(const auto& b:n.npcBuffs)if(b.invisible&&!b.addonAura&&(b.remainingMs||b.indefinite))return true;
        return false;
    }
    /// 4.98 WorldObject::CanDetectInvisibilityOf, a character looking at a
    /// creature: every invisibility type the creature holds must be among the
    /// character's m_invisibilityDetect types (MOD_INVISIBILITY_DETECT,
    /// Detect Invisibility) with a detect value at least the creature's.
    // an addon's invisibility counts where the character stands in a zone or area whose autocast spell_area
    // row grants a detection of its type and amount (the reference's quest-bound sight); elsewhere the realm
    // cannot grant every detection the reference may (items, quest and script casts), and the creature is seen.
    bool npcInvisibleTo(const LocalRealmPlayer& p,const LocalRealmNpc& n) const {
        uint32_t mask=0;int64_t value[15]{};
        const auto guard=areaInvisGuard.find(p.guid);
        const auto guarded=[&](const LocalNpcBuff& b){
            // INVISIBILITY_DRUNK (6) needs no guard: the realm knows the character's whole detection of it (its drunk
            // value and fake inebriation, Player::UpdateInvisibilityDrunkDetect) - the Wild Wolpertinger's 39707.
            if(!b.addonAura||b.invisibleType==6)return true;
            if(guard==areaInvisGuard.end())return false;
            for(const auto& [type,amount]:guard->second)if(type==b.invisibleType&&int64_t(amount)>=b.invisibility)return true;
            return false;};
        for(const auto& b:n.npcBuffs)if(b.invisible&&(b.remainingMs||b.indefinite)&&b.invisibleType<15&&guarded(b)){mask|=1u<<b.invisibleType;value[b.invisibleType]+=b.invisibility;}
        if(!mask)return false;
        uint32_t detectMask=0;int64_t detect[15]{};
        if(const auto held=areaInvisDetect.find(p.guid);held!=areaInvisDetect.end())
            for(const auto& [type,amount]:held->second)if(type<15){detectMask|=1u<<type;detect[type]+=amount;}
        if(content)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
            if(const auto* s=content->spell(a.spellId);s&&s->buffInvisDetect&&s->buffInvisDetectType<15&&s->unsupportedReason.empty()){
                detectMask|=1u<<s->buffInvisDetectType;detect[s->buffInvisDetectType]+=s->buffInvisDetect;}
        // Player::UpdateInvisibilityDrunkDetect: INVISIBILITY_DRUNK is detected while the larger of the drunk value and
        // PLAYER_FAKE_INEBRIATION (the worn MOD_FAKE_INEBRIATE equip spells: the Synthebrew Goggles) is not zero, at that value.
        // (The reference's SetValue replaces a MOD_INVISIBILITY_DETECT amount of type 6 added before; the larger is kept here.)
        if(const int64_t drunk=std::max<int64_t>(p.drunk,localWornFakeInebriation(p));drunk>0){detectMask|=1u<<6;detect[6]=std::max(detect[6],drunk);}
        // a worn item's equip MOD_INVISIBILITY_DETECT (the Spectrecles' 37468, type 7).
        for(unsigned i=0;i<15;++i)if(mask&(1u<<i))if(const int64_t worn=localWornInvisibilityDetect(p,i)){detectMask|=1u<<i;detect[i]+=worn;}
        if((mask&detectMask)!=mask)return true;
        for(unsigned i=0;i<15;++i)if((mask&(1u<<i))&&detect[i]<value[i])return true;
        return false;
    }
    void npcSetUnitFlags(LocalRealmNpc& n,uint32_t flags,bool set) {
        const uint32_t current=npcRawUnitFlags(n);
        n.npcUnitFlags=set?current|flags:current&~flags;n.npcUnitFlagsOverride=true;
    }
    /// The creature's faction: SET_FACTION's override, else the template's.
    uint32_t npcFaction(const LocalRealmNpc& n) const {
        if(n.npcFactionOverride)return n.npcFactionOverride;
        const auto* def=content->npc(n.entry);return def?def->faction:0u;
    }
    /// Creature::InitializeReactState: REACT_AGGRESSIVE (2) until SET_REACT_STATE.
    // 2.79: a feign death aura holds the creature passive; its removal runs
    // InitializeReactState (the template default: 255 here, set at application).
    uint8_t npcReactState(const LocalRealmNpc& n) const {
        // spell_uldaman_stoned_aura: REACT_PASSIVE while the aura lasts (REACT_AGGRESSIVE again at its removal).
        for(const auto& b:n.npcBuffs)if((b.selfControl==3||b.selfControl==6)&&(b.remainingMs||b.indefinite))return 0; // 4.1368 Stoneform too
        return localNpcFeigning(n)?0:n.npcReactState==255?2:n.npcReactState;
    }
    /// Unit::UpdateSpeed for the creature's run speed from its own buffs: the
    /// largest MOD_INCREASE_SPEED bonus times the strongest MOD_DECREASE_SPEED
    /// slow; UNIT_FLAG_DISABLE_MOVE holds it in place. A player's snares ride
    /// localNpcPursuitDistance.
    float npcSpeedMultiplier(const LocalRealmNpc& n) const {
        if(npcUnitFlags(n)&kLocalUnitFlagDisableMove)return 0.f;
        int32_t bonus=0,slow=0;
        for(const auto& b:n.npcBuffs)if(b.remainingMs||b.indefinite){if(b.speedPct>0)bonus=std::max(bonus,b.speedPct);else if(b.speedPct<0)slow=std::min(slow,b.speedPct);}
        return float(100+std::min(bonus,1000))/100.f*float(100+std::max(slow,-99))/100.f;
    }
    /// 4.1614 Unit::UpdateSpeed MOVE_RUN for a ground hull its player drives: its own speed buffs (the largest bonus -
    /// MOD_INCREASE_SPEED or MOD_SPEED_NOT_STACK - times the strongest slow). UNIT_FLAG_DISABLE_MOVE is left to the seat.
    float npcHullRunSpeedFactor(const LocalRealmNpc& n) const {
        int32_t bonus=0,slow=0;
        for(const auto& b:n.npcBuffs)if(b.remainingMs||b.indefinite){if(b.speedPct>0)bonus=std::max(bonus,b.speedPct);else if(b.speedPct<0)slow=std::min(slow,b.speedPct);}
        return float(100+std::min(bonus,1000))/100.f*float(100+std::max(slow,-99))/100.f;
    }
    /// 4.1527 Unit::UpdateSpeed MOVE_FLIGHT for a creature its player controls (the driven hull): the largest
    /// MOD_INCREASE_FLIGHT_SPEED (206) times every MOD_FLIGHT_SPEED_NOT_STACKING (210) of the hull's own buffs. NOT
    /// kept: the charmer's own 206, which AC also reads for some spells (owner_speed_mod).
    float npcHullFlightSpeedFactor(const LocalRealmNpc& n) const {
        int32_t main=0;float stack=1.f;
        for(const auto& b:n.npcBuffs)if((b.remainingMs||b.indefinite)&&b.flightSpeedPct>0) {
            if(b.flightSpeedStacks)stack*=float(100+std::min<int32_t>(b.flightSpeedPct,1000))/100.f;
            else main=std::max<int32_t>(main,b.flightSpeedPct);
        }
        return float(100+std::min(main,1000))/100.f*stack;
    }
    /// MOD_RESISTANCE of the creature's buffs for a school mask.
    int32_t npcBuffResistance(const LocalRealmNpc& n,uint32_t schoolMask) const {
        int32_t sum=0;for(const auto& b:n.npcBuffs)if(b.remainingMs||b.indefinite){if(b.resistanceSchool&schoolMask)sum+=b.resistance;if(b.resistanceSchool2&schoolMask)sum+=b.resistance2;}return sum;
    }
    /// 3.56 Unit::GetTotalAuraMultiplier over one percentage field of the live
    /// buffs: each amount multiplies (AddPct), except that of an
    /// EXCLUSIVE_SAME_EFFECT group only the largest |amount| counts.
    static float npcBuffMultiplier(const LocalRealmNpc& n,int32_t LocalNpcBuff::*pct,uint32_t LocalNpcBuff::*group,uint8_t schoolMask=0,
                                   uint8_t LocalNpcBuff::*school=nullptr) {
        float multiplier=1.f;std::map<uint32_t,int32_t> best;
        for(const auto& b:n.npcBuffs) {
            if(!(b.remainingMs||b.indefinite)||!(b.*pct)||(school&&!(b.*school&schoolMask)))continue;
            const uint32_t g=group?b.*group:0u;
            if(!g){multiplier*=1.f+float(b.*pct)/100.f;continue;}
            auto [it,fresh]=best.emplace(g,b.*pct);
            if(!fresh&&std::abs(it->second)<std::abs(b.*pct))it->second=b.*pct;
        }
        for(const auto& [g,amount]:best)multiplier*=1.f+float(amount)/100.f;
        return multiplier;
    }
    /// 3.56 Creature::UpdateArmor: GetTotalAuraModValue(UNIT_MOD_ARMOR) - the
    /// template's armor plus MOD_RESISTANCE (TOTAL_VALUE), times the
    /// MOD_RESISTANCE_PCT multiplier (TOTAL_PCT), truncated to int32.
    uint32_t npcArmor(const LocalRealmNpc& n,const LocalNpcDefinition& def) const {
        const auto* rolled=localCreatureLevelOrTemplate(n.entry,n.level); // 4.1039 the rolled level's armor (4.1138 or an updated template's)
        const auto* heroic=n.difficultyEntry?localHeroicLevel(n.difficultyEntry,n.level):nullptr; // 4.1047
        const float value=float(int64_t(heroic?heroic->armor:rolled?rolled->armor:def.armor)+npcBuffResistance(n,1))*npcBuffMultiplier(n,&LocalNpcBuff::armorPct,&LocalNpcBuff::armorGroup);
        return uint32_t(std::clamp<int64_t>(int64_t(value),0,1000000000));
    }
    uint32_t smartCounter(const LocalRealmNpc& n,uint32_t id) const {
        for(const auto& c:n.smartCounters)if(c.first==id)return c.second;return 0;
    }
    /// SmartScript::StoreCounter, then its COUNTER_SET rows.
    void smartStoreCounter(LocalRealmNpc& n,uint32_t id,uint32_t value,bool reset,bool subtract,const std::vector<LocalRealmPlayer*>& players) {
        auto it=std::find_if(n.smartCounters.begin(),n.smartCounters.end(),[&](const auto& c){return c.first==id;});
        if(it!=n.smartCounters.end()){if(!reset&&!subtract)it->second+=value;else if(subtract)it->second-=value;else it->second=value;}
        else if(n.smartCounters.size()<32)n.smartCounters.push_back({id,value});
        smartFireEvents(n,kLocalSmartEventCounterSet,0,players,id);
    }
    /// SmartAI::SetData: the value stored (aiDataSet), then the DATA_SET
    /// rows of the receiving creature, the sender as their invoker.
    void smartSetData(LocalRealmNpc& receiver,uint32_t id,uint32_t value,uint64_t sender,const std::vector<LocalRealmPlayer*>& players) {
        // 3.04: a ported C++ script's own SetData (UnitAI::SetData).
        if(auto* ai=bindAI(receiver,players)){ai->setData(id,value);return;}
        auto it=std::find_if(receiver.smartData.begin(),receiver.smartData.end(),[&](const auto& d){return d.first==id;});
        if(it!=receiver.smartData.end())it->second=value;
        else if(receiver.smartData.size()<32)receiver.smartData.push_back({id,value});
        smartFireEvents(receiver,kLocalSmartEventDataSet,sender,players,id,value);
    }
    /// SmartAI::GetData: the stored value, 0 when none was set.
    uint32_t smartGetData(const LocalRealmNpc& n,uint32_t id) const {
        for(const auto& d:n.smartData)if(d.first==id)return d.second;
        return 0;
    }
    /// A creature buff leaving (expiry, REMOVE_AURAS, death): MOD_INCREASE_HEALTH
    /// gives its amount back (health follows, never below 1),
    /// MOD_INCREASE_HEALTH_PERCENT keeps the health percentage.
    void npcBuffRemoved(LocalRealmNpc& n,const LocalNpcBuff& b) {
        // P14 spell_q11396_11399_force_shield_arcane_purple_x3's OnEffectRemove only lifts SetImmuneToPC: the stun its apply set stays.
        if(b.selfControl==7)npcSetUnitFlags(n,kLocalUnitFlagStunned,true);
        if(b.removalHeal)queueRemovalHeal(b.casterGuid,b.removalHeal); // 4.52 Haunt
        if(!b.maxHealth)return;
        const int64_t delta=b.maxHealth;
        if(b.maxHealthKeepPct) {
            // P14 HandleAuraModIncreaseMaxHealth at the removal: the percentage of the old maximum, ceil, at least 1 (a living holder).
            const double pct=n.maxHealth?double(n.health)/double(n.maxHealth):1.0;
            n.maxHealth=uint32_t(std::clamp<int64_t>(int64_t(n.maxHealth)-delta,1,1000000000));
            if(!n.dead&&n.health)n.health=std::clamp<uint32_t>(uint32_t(std::ceil(double(n.maxHealth)*pct)),1u,n.maxHealth);
        } else if(b.maxHealthPct) {
            const float pct=n.maxHealth?float(n.health)/float(n.maxHealth):1.f;
            n.maxHealth=uint32_t(std::clamp<int64_t>(int64_t(n.maxHealth)-delta,1,1000000000));
            if(!n.dead)n.health=std::clamp<uint32_t>(uint32_t(float(n.maxHealth)*pct),1u,n.maxHealth);
        } else {
            n.maxHealth=uint32_t(std::clamp<int64_t>(int64_t(n.maxHealth)-delta,1,1000000000));
            if(!n.dead){if(delta>0)n.health=uint32_t(int64_t(n.health)>delta?int64_t(n.health)-delta:1);n.health=std::min(n.health,n.maxHealth);}
        }
    }
    template<class Pred> bool npcEraseBuffs(LocalRealmNpc& n,Pred pred) {
        const auto before=n.npcBuffs.size();
        std::vector<uint32_t> linked;
        std::vector<std::pair<uint32_t,uint64_t>> removalCasts; // P14 f7 (cast, the aura's caster)
        for(auto& b:n.npcBuffs)if(pred(b)) {
            npcBuffRemoved(n,b);
            // P14 f7 Aura::HandleAuraSpecificMods' removal link (spell_linked_spell, negative trigger): the holder casts the linked self buff on
            // itself, triggered, the aura's caster as original caster - for every removal but death (Incite Rage 29612 -> Exhausted 29650).
            if(!n.dead&&n.health)if(const uint32_t cast=localNpcRemovalCast(b.spellId))removalCasts.emplace_back(cast,b.casterGuid);
            // HandleAuraLinked (remove): the linked aura the holder cast goes too.
            if(const auto* d=content->spell(b.spellId);d&&d->npcLinkedSpellId)linked.push_back(d->npcLinkedSpellId);
        }
        std::erase_if(n.npcBuffs,pred);
        for(const auto id:linked)npcEraseLinkedBuff(n,id);
        for(const auto& [cast,casterGuid]:removalCasts)if(const auto* inner=content->spell(cast);inner&&npcSpellUsable(inner,1)) {
            static const std::vector<LocalRealmPlayer*> noPlayers;
            auto* caster=npc(casterGuid);npcApplyPositive(caster&&!caster->dead?*caster:n,n,*inner,noPlayers);
        }
        if(before!=n.npcBuffs.size())npcRescaleSwingTimers(n); // 3.15: a haste buff gone rescales the running swing
        return before!=n.npcBuffs.size();
    }
    /// The aura a linked aura's holder cast on itself (it links no further).
    void npcEraseLinkedBuff(LocalRealmNpc& n,uint32_t spellId) {
        for(auto& b:n.npcBuffs)if(b.spellId==spellId&&b.casterGuid==n.guid)npcBuffRemoved(n,b);
        std::erase_if(n.npcBuffs,[&](const LocalNpcBuff& b){return b.spellId==spellId&&b.casterGuid==n.guid;});
    }
    /// 4.1094 spell_gen_clear_debuffs: Unit::RemoveOwnedAuras of every non-positive,
    /// non-passive aura - the characters' controls, slows, periodic damage and
    /// debuff slots on the creature, and its own negative auras.
    static constexpr uint32_t kLocalClearAllDebuffsSpell=34098;
    void npcClearDebuffs(LocalRealmNpc& n) {
        n.controls.clear();n.snares.clear();n.damageAuras.clear();n.stormstrikeAuras.clear();
        // A held aura is harmful when it worsens the creature (SpellInfo::IsPositive false).
        npcEraseBuffs(n,[&](const LocalNpcBuff& b){
            const auto* d=content->spell(b.spellId);if(d&&d->passive)return false;
            return b.damageTakenPct>0||b.damageTakenFlat>0||b.speedPct<0||b.hastePct<0||b.damagePct<0||b.castSpeedPct<0||
                b.hitChancePct<0||b.resistance<0||b.maxHealth<0||b.maxHealthPct<0||b.healingPct<0;
        });
    }
    void npcClearBuffs(LocalRealmNpc& n){npcEraseBuffs(n,[](const LocalNpcBuff&){return true;});}
    /// 4.1360 a creature's dispel at an ally creature: the characters' auras on it whose spell has the dispel type.
    void npcDispelAllyAuras(const LocalRealmNpc& caster,LocalRealmNpc& m,const LocalSpellDefinition& d,uint8_t dispelType=0) {
        // each DISPEL effect draws from its own type's auras (Spell::EffectDispel per effect).
        if(!dispelType){for(const uint8_t t:{d.npcDispelType,d.npcDispelType2,d.npcDispelType3})if(t)npcDispelAllyAuras(caster,m,d,t);return;}
        // P14 DISPEL_ALL (7): DISPEL_ALL_MASK - magic, curse, disease and poison.
        const auto ofType=[&](uint32_t spell){const auto* s=content->spell(spell);return s&&!s->passive&&
            (dispelType==7?s->dispelType>=1&&s->dispelType<=4:s->dispelType==dispelType);};
        // (kind, index): 0 periodic damage, 1 control, 2 slow, 3 a character's debuff among the creature's buffs.
        std::vector<std::pair<uint8_t,size_t>> list;
        for(size_t i=0;i<periodicDamage.size();++i){const auto& a=periodicDamage[i];if(a.target==m.guid&&a.remaining&&ofType(a.spell))list.push_back({0,i});}
        for(size_t i=0;i<m.controls.size();++i)if(m.controls[i].remainingMs&&ofType(m.controls[i].spellId))list.push_back({1,i});
        for(size_t i=0;i<m.snares.size();++i)if(m.snares[i].remainingMs&&ofType(m.snares[i].spellId))list.push_back({2,i});
        for(size_t i=0;i<m.npcBuffs.size();++i){const auto& b=m.npcBuffs[i];if((b.remainingMs||b.indefinite)&&b.casterGuid!=m.guid&&!npc(b.casterGuid)&&ofType(b.spellId))list.push_back({3,i});}
        std::vector<std::pair<uint8_t,size_t>> drawn;
        for(uint32_t n=0;n<d.npcDispelCount&&!list.empty();++n) {
            const auto pick=size_t(meleeRoll(uint32_t(list.size()-1)));
            drawn.push_back(list[pick]);list.erase(list.begin()+std::ptrdiff_t(pick));
        }
        std::vector<uint32_t> gone;
        for(const auto& [kind,i]:drawn) {
            if(kind==0){gone.push_back(periodicDamage[i].spell);periodicDamage[i].remaining=0;}
            else if(kind==1){gone.push_back(m.controls[i].spellId);m.controls[i].remainingMs=0;}
            else if(kind==2){gone.push_back(m.snares[i].spellId);m.snares[i].remainingMs=0;}
            else {gone.push_back(m.npcBuffs[i].spellId);m.npcBuffs[i].remainingMs=0;m.npcBuffs[i].indefinite=false;}
        }
        if(!gone.empty())LOG_INFO("[LOCAL_NPC_SPELL] ally dispel npc=",caster.guid," spell=",d.id," target=",m.guid," removed=",gone.size());
        for(const auto aura:gone)dispelLog(caster.guid,m.guid,d.id,aura,false,caster.mapId,caster.instanceId,caster.x,caster.y,caster.z); // P20 LAN269
    }
    /// 2.53 Unit::RemoveAurasWithInterruptFlags on the creature's own auras:
    /// every buff whose spell carries one of `flags` leaves, but `exceptSpell`.
    bool npcInterruptBuffs(LocalRealmNpc& n,uint32_t flags,uint32_t exceptSpell=0) {
        if(n.npcBuffs.empty())return false;
        return npcEraseBuffs(n,[&](const LocalNpcBuff& b){
            const auto* d=content->spell(b.spellId);
            const bool gone=d&&(d->auraInterruptFlags&flags)&&b.spellId!=exceptSpell;
            if(gone)LOG_INFO("[LOCAL_NPC_AURA] interrupt npc=",n.guid," spell=",b.spellId," flags=",flags);
            return gone;});
    }
    /// 2.58 Aura::TriggerProcOnEvent for the creature's charge-only auras: a
    /// melee hit (white: 0x4, a melee-class spell: 0x10) that lands (NORMAL or
    /// CRITICAL) spends a charge at the proc chance; the aura ends with the last.
    /// P14 set while a character's own strike is carried as the aura caster's (npcHolderWeaponStrike): the creature did not
    /// deal it, so its DONE side - procs, charges, DAMAGED_TARGET rows - stays out.
    bool npcDoneSideSuppressed=false;
    void npcDoneMeleeProc(LocalRealmNpc& n,bool spell,LocalMeleeOutcome outcome) {
        if(npcDoneSideSuppressed)return; // P14
        if(outcome==LocalMeleeOutcome::Miss||outcome==LocalMeleeOutcome::Resist||outcome==LocalMeleeOutcome::Dodge||outcome==LocalMeleeOutcome::Parry||outcome==LocalMeleeOutcome::Immune)return;
        const uint32_t flag=spell?0x10u:0x4u;
        bool spent=false;
        for(auto& b:n.npcBuffs) {
            if(!b.doneMeleeCharges||!(b.doneMeleeFlags&flag))continue;
            if(b.doneMeleeChance<100&&meleeRoll(99)>=b.doneMeleeChance)continue;
            if(!--b.doneMeleeCharges){spent=true;LOG_INFO("[LOCAL_NPC_AURA] charges spent npc=",n.guid," spell=",b.spellId);}
        }
        if(spent)npcEraseBuffs(n,[](const LocalNpcBuff& b){return b.doneMeleeFlags&&!b.doneMeleeCharges;});
    }
    /// 2.61 Aura::TriggerProcOnEvent for the creature's taken-hit charge auras:
    /// a hit of the event type (`flag`: 0x8 white melee, 0x80 auto shot, 0x20 /
    /// 0x200 / 0x2000 / 0x20000 the spell classes, 0x80000 periodic; any of
    /// them is TAKEN_DAMAGE 0x100000) whose hit mask (Unit::createProcHitMask:
    /// NORMAL or CRITICAL, plus BLOCK when blocked) meets the entry's mask
    /// (NORMAL | CRITICAL by default) spends a charge at the chance.
    void npcTakenHitProc(LocalRealmNpc& n,uint32_t flag,LocalMeleeOutcome outcome,bool blocked) {
        if(n.npcBuffs.empty())return;
        uint32_t hit=0;
        switch(outcome) {
            // P14 Unit::createProcHitMask: VICTIMSTATE_IS_IMMUNE / SPELL_MISS_IMMUNE is PROC_HIT_IMMUNE (0x100) - only an entry naming it
            // spends a charge (Viscous Shield 38026's spell_proc row).
            case LocalMeleeOutcome::Immune:hit=0x100u;break;
            case LocalMeleeOutcome::Miss:case LocalMeleeOutcome::Dodge:case LocalMeleeOutcome::Parry:
            case LocalMeleeOutcome::Resist:case LocalMeleeOutcome::Deflect:case LocalMeleeOutcome::Reflect:break;
            case LocalMeleeOutcome::Critical:hit=0x2u;break;
            default:hit=0x1u;break;
        }
        if(hit&&(blocked||outcome==LocalMeleeOutcome::Block))hit|=0x40u;
        if(!hit)return;
        bool spent=false;
        uint32_t castSelf=0; // P14 R5 F8
        for(auto& b:n.npcBuffs) {
            if(!b.takenHitCharges||!(b.takenHitFlags&(flag|0x100000u)))continue;
            if(!(hit&(b.takenHitMask?b.takenHitMask:0x3u)))continue;
            if(b.takenHitChance<100&&meleeRoll(99)>=b.takenHitChance)continue;
            if(!--b.takenHitCharges){spent=true;if(b.takenHitCastSpell)castSelf=b.takenHitCastSpell;LOG_INFO("[LOCAL_NPC_AURA] taken charges spent npc=",n.guid," spell=",b.spellId);}
        }
        if(spent)npcEraseBuffs(n,[](const LocalNpcBuff& b){return b.takenHitFlags&&!b.takenHitCharges;});
        // P14 R5 F8 AuraEffect::HandleProcTriggerSpellAuraProc: the proc casts its trigger, a MOD_STUN at TARGET_UNIT_CASTER (the holder is the
        // triggered spell's caster), at the holder - the creature holds the stun for its duration as its own control (selfControl 1).
        if(castSelf&&!n.dead&&content)if(const auto* sd=content->spell(castSelf);sd&&sd->durationMs&&n.npcBuffs.size()<kLocalMaxNpcBuffs) {
            npcEraseBuffs(n,[&](const LocalNpcBuff& b){return b.spellId==castSelf;});
            LocalNpcBuff sb;sb.spellId=castSelf;sb.remainingMs=sb.durationMs=sd->durationMs;sb.casterGuid=n.guid;sb.selfControl=1;
            npcCancelChannelOrCast(n);n.npcNextSwingSpellId=0;n.npcBuffs.push_back(sb);
            LOG_INFO("[LOCAL_NPC_AURA] taken-hit self cast npc=",n.guid," spell=",castSelf," durationMs=",sd->durationMs);
        }
    }
    /// The TAKEN proc flag of a hit on a creature by its damage class.
    static uint32_t npcTakenHitFlag(const LocalSpellDefinition* d,bool periodic,bool rangedAuto) {
        if(periodic)return 0x80000u;
        if(rangedAuto)return 0x80u;
        if(!d)return 0x8u;
        switch(d->sourceDamageClass){case 1:return 0x20000u;case 2:return 0x20u;case 3:return 0x200u;default:return 0x2000u;}
    }
    /// 2.53 WorldObject::CanDetectStealthOf, a character looking at a creature:
    /// inside the character's combat reach it is seen, behind the character
    /// never, otherwise within (30 + 5 per level above 1 - stealth) * 0.3 yd
    /// plus the reach, capped at MAX_PLAYER_STEALTH_DETECT_RANGE (30 yd).
    bool npcStealthDetectedBy(const LocalRealmPlayer& p,const LocalRealmNpc& n) const {
        bool stealthed=false;int64_t value=0;
        for(const auto& b:n.npcBuffs)if(b.stealthed&&(b.remainingMs||b.indefinite)){stealthed=true;value+=b.stealth;}
        if(!stealthed)return true;
        if(p.dead)return false;
        const float dx=n.x-p.x,dy=n.y-p.y,dz=n.z-p.z;const float distance=std::sqrt(dx*dx+dy*dy+dz*dz);
        const float reach=kLocalDefaultCombatReach;
        if(distance<reach)return true;
        if(!localHasInArcPi(p.x,p.y,p.orientation,n.x,n.y))return false;
        // m_stealthDetect: the character's MOD_STEALTH_DETECT (Track Hidden).
        int64_t detect=0;
        if(content)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
            if(const auto* s=content->spell(a.spellId);s&&s->buffStealthDetect&&s->unsupportedReason.empty())detect+=s->buffStealthDetect;
        // a learned talent's MOD_STEALTH_DETECT (Heightened Senses).
        if(content&&validLocalTalents(p))for(auto [id,rank]:p.talents)if(const auto* s=localTalentSpell(*content,id,rank);s&&s->passive&&
            s->unsupportedReason.empty()&&s->passiveStealthDetect&&(s->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,*content,*s))detect+=s->passiveStealthDetect;
        const int64_t detection=30+int64_t(std::max<uint32_t>(p.level,1)-1)*5+detect-value;
        const float range=std::min(float(detection)*0.3f+reach,30.f);
        return distance<=range;
    }
    // ------------------------------------------------------------------ targets
    /// SmartScript::GetTargets for the supported selectors. Player selectors
    /// read the threat list (SelectTarget MaxThreat/MinThreat/Random) and the
    /// map; creature selectors the authority's creatures.
    std::vector<SmartUnit> smartTargets(LocalRealmNpc& n,const LocalNpcSpellProfile& r,uint64_t invoker,const std::vector<LocalRealmPlayer*>& players) {
        std::vector<SmartUnit> out;
        const auto onMap=[&](const LocalRealmPlayer* p){return p&&p->mapId==n.mapId&&p->instanceId==n.instanceId;};
        const auto alive=[&](const LocalRealmPlayer* p){return onMap(p)&&!p->dead&&p->health;};
        // 2.39: the selectors' powerType + 1 (t3) keeps the characters whose
        // resource it names (PowerUsersSelector: mana 1, rage 2, focus 3, energy 4, runic power 7).
        const auto powerMatches=[&](const LocalRealmPlayer* p){
            if(!r.t3)return true;
            switch(r.t3){case 1:return p->resourceType==LocalResourceType::Mana;case 2:return p->resourceType==LocalResourceType::Rage;
                case 4:return p->resourceType==LocalResourceType::Energy;case 7:return p->resourceType==LocalResourceType::RunicPower;default:return false;}
        };
        const auto threatPlayers=[&](float maxDist,bool playerOnly,bool withTank){
            std::vector<LocalRealmPlayer*> list;
            for(size_t i=0;i<n.threat.size();++i){const auto& e=n.threat[i];if(!e.guid)continue;
                auto* p=player(e.guid,players);if(!p||p->dead||!p->health||!npcCanAttack(*p,n))continue;
                if(maxDist>0&&distance2(*p,n)>maxDist*maxDist)continue;
                if(!withTank&&e.guid==n.targetGuid)continue;
                if(!powerMatches(p))continue;
                // DefaultTargetSelector's aura < 0 arm (UnitAI.h:88-98 at the
                // pin): the fourth parameter names an aura the target must not
                // carry; a powerType selection (PowerUsersSelector) ignores it.
                if(!r.t3&&r.t4&&localPlayerHasAura(*p,r.t4))continue;
                list.push_back(p);}
            (void)playerOnly;return list;
        };
        const auto sortedThreat=[&](std::vector<LocalRealmPlayer*> list){
            std::stable_sort(list.begin(),list.end(),[&](const auto* a,const auto* b){
                uint64_t ta=0,tb=0;for(const auto& e:n.threat){if(e.guid==a->guid)ta=e.amount;if(e.guid==b->guid)tb=e.amount;}
                return ta>tb;});
            return list;
        };
        switch(r.target) {
            case kLocalSmartTargetSelf:out.push_back({nullptr,&n});break;
            case kLocalSmartTargetVictim:if(auto* p=player(n.targetGuid,players))out.push_back({p,nullptr});
                else if(const auto* v=pet(n.targetGuid);v&&!v->dead)out.push_back({nullptr,nullptr,nullptr,v->guid}); // 4.1074 an owned creature victim
                else if(auto* m=npc(n.targetGuid);m&&m!=&n&&!m->dead&&npcsCanFight(n,*m))out.push_back({nullptr,m}); // 4.1083 a creature victim
                break;
            case kLocalSmartTargetHostileSecond:{auto list=sortedThreat(threatPlayers(float(r.t1),r.t2!=0,false));if(!list.empty())out.push_back({list.front(),nullptr});break;}
            case kLocalSmartTargetHostileLast:{auto list=sortedThreat(threatPlayers(float(r.t1),r.t2!=0,true));if(!list.empty())out.push_back({list.back(),nullptr});break;}
            case kLocalSmartTargetHostileRandom:{auto list=threatPlayers(float(r.t1),r.t2!=0,true);if(!list.empty())out.push_back({list[meleeRoll(uint32_t(list.size()-1))],nullptr});break;}
            case kLocalSmartTargetHostileRandomNotTop:{auto list=threatPlayers(float(r.t1),r.t2!=0,false);if(!list.empty())out.push_back({list[meleeRoll(uint32_t(list.size()-1))],nullptr});break;}
            case kLocalSmartTargetInvoker:
                if(auto* p=player(invoker,players))out.push_back({p,nullptr});
                else if(auto* m=npc(invoker))out.push_back({nullptr,m});
                break;
            // SMART_TARGET_ACTION_INVOKER_VEHICLE: the vehicle the invoking
            // character rides (Unit::GetVehicleBase), if any.
            case kLocalSmartTargetInvokerVehicle:
                if(auto* p=player(invoker,players);p&&p->vehicleGuid)if(auto* m=npc(p->vehicleGuid))out.push_back({nullptr,m});
                break;
            // SMART_TARGET_VEHICLE_PASSENGER: the passengers of the creature's own vehicle seats in the seat mask
            // (0: every seat) - its accessories (vehicleRiders) and a character that rides it.
            case kLocalSmartTargetVehiclePassenger:
                if(!n.vehicleId)break;
                for(const auto& rider:vehicleRiders)if(rider.vehicle==n.guid&&(!r.t1||(r.t1&(1u<<rider.seat))))if(auto* m=npc(rider.rider);m&&!m->npcUnsummoned)out.push_back({nullptr,m});
                for(auto* p:players)if(p&&p->vehicleGuid==n.guid&&(!r.t1||(r.t1&(1u<<p->vehicleSeat))))out.push_back({p,nullptr});
                break;
            case kLocalSmartTargetClosestPlayer:{
                LocalRealmPlayer* best=nullptr;float bestD=float(r.t1)*float(r.t1);
                for(auto* p:players)if(alive(p)){const float d=distance2(*p,n);if(d<=bestD&&(!best||d<distance2(*best,n))){best=p;bestD=d;}}
                if(best)out.push_back({best,nullptr});break;}
            case kLocalSmartTargetClosestEnemy:{
                LocalRealmPlayer* best=nullptr;const float lim=r.t1?float(r.t1):100.f;float bestD=lim*lim;
                for(auto* p:players)if(alive(p)&&npcCanAttack(*p,n)){const float d=distance2(*p,n);if(d<=bestD&&(!best||d<distance2(*best,n))){best=p;bestD=d;}}
                if(best)out.push_back({best,nullptr});break;}
            case kLocalSmartTargetThreatList:{
                for(auto* p:threatPlayers(0,false,true))if(!r.t1||localWithinCombatRange(distance2(*p,n),localCreatureCombatReach(content->npc(n.entry)),kLocalDefaultCombatReach,float(r.t1)))out.push_back({p,nullptr});
                break;}
            case kLocalSmartTargetCreatureRange:case kLocalSmartTargetCreatureDistance:case kLocalSmartTargetClosestCreature:case kLocalSmartTargetCreatureGuid:{
                const uint32_t entry=r.t1;
                LocalRealmNpc* closest=nullptr;float closestD=0;
                const auto [minDist,maxDist,living]=smartTargetParams(r);
                for(auto& m:npcs) {
                    if(&m==&n||m.mapId!=n.mapId||m.instanceId!=n.instanceId||m.npcDespawned)continue;
                    if(r.target==kLocalSmartTargetCreatureGuid){if(!entry||m.spawnId!=entry||(r.t2&&m.entry!=r.t2))continue;out.push_back({nullptr,&m});break;} // 4.1296 guid 0: no spawn
                    if(entry&&m.entry!=entry)continue;
                    const float d=distance2(n.x,n.y,n.z,m.x,m.y,m.z);
                    if(living==1&&m.dead)continue;if(living==2&&!m.dead)continue;
                    if(r.target==kLocalSmartTargetClosestCreature){if(d<=maxDist*maxDist&&(!closest||d<closestD)){closest=&m;closestD=d;}continue;}
                    if(d<minDist*minDist||d>maxDist*maxDist)continue;
                    out.push_back({nullptr,&m});
                }
                if(closest)out.push_back({nullptr,closest});
                break;}
            // 2.47: SMART_TARGET_CLOSEST_GAMEOBJECT (GetClosestGameObjectWithEntry:
            // source->FindNearestGameObject(entry,maxSearchRange,onlySpawned) -
            // the static-world twin of the closest-creature search above; a
            // dormant (pooled-absent) object is never "physically present" so
            // is skipped the same way a despawned creature is above. onlySpawned
            // is compile-time forced to false (generate_npc_spell_profiles.py),
            // so no further filter on it is needed here (4.1635: or set for an
            // entry only ever summoned, whose standing objects are all spawned).
            case kLocalSmartTargetClosestGameObject:{
                const uint32_t entry=r.t1;const float maxDist=r.t2?float(r.t2):100.f;
                const LocalGameObject* closest=nullptr;float closestD=0;
                if(content&&!n.instanceId)for(const auto& o:content->gameObjects) {
                    if(entry&&o.entry!=entry)continue;
                    if(o.mapId!=n.mapId)continue;
                    const auto* state=objectState(o.id);if(state&&state->status==kLocalGameObjectDormant)continue;
                    const float d=distance2(n.x,n.y,n.z,o.x,o.y,o.z);
                    if(d<=maxDist*maxDist&&(!closest||d<closestD)){closest=&o;closestD=d;}
                }
                // in the open world the catalog's placed objects too (quest, event and pooled objects present now).
                if(content&&!n.instanceId)for(const auto* o:content->questObjectsNear(n.mapId,n.x,n.y,maxDist)) {
                    if(entry&&o->entry!=entry)continue;
                    if((o->eventId&&!std::binary_search(activeWorldEvents.begin(),activeWorldEvents.end(),o->eventId))||worldObjectDespawned(o->id))continue;
                    const float d=distance2(n.x,n.y,n.z,o->x,o->y,o->z);
                    if(d<=maxDist*maxDist&&(!closest||d<closestD)){closest=o;closestD=d;}
                }
                // 2.97: inside an instance, the objects of its map.
                // and in the open world its script objects (instance 0).
                if(content)for(const auto* o:content->instanceObjectsNear(n.mapId,n.x,n.y,maxDist)) {
                    if(entry&&o->entry!=entry)continue;
                    if(!n.instanceId!=o->worldObject)continue;
                    if(!localNpcSharesObjectPhase(n,*o))continue; // 4.1601 IsWithinDistInMap's InSamePhase
                    const float d=distance2(n.x,n.y,n.z,o->x,o->y,o->z);
                    if(d<=maxDist*maxDist&&(!closest||d<closestD)){closest=o;closestD=d;}
                }
                // and the summoned objects of the entry (an object the realm only places as a summon:
                // the Grim Guzzler's Dark Iron Ale Mug), through an adapter the action reads by its guid.
                const LocalTransientObject* placed=nullptr;
                if(entry)for(const auto& o:transientObjects) {
                    if(o.entry!=entry||o.mapId!=n.mapId||o.instanceId!=n.instanceId)continue;
                    const float d=distance2(n.x,n.y,n.z,o.x,o.y,o.z);
                    if(d<=maxDist*maxDist&&(!closest||d<closestD)&&(!placed||d<closestD)){placed=&o;closestD=d;}
                }
                if(placed) {
                    if(smartTransientAdapters.size()>=128)smartTransientAdapters.pop_front();
                    LocalGameObject a;a.id=uint32_t(placed->guid);a.entry=placed->entry;a.displayId=placed->displayId;a.mapId=placed->mapId;
                    a.x=placed->x;a.y=placed->y;a.z=placed->z;a.orientation=placed->orientation;a.scale=placed->scale;
                    a.instanceObject=placed->instanceId!=0;a.catalogObject=placed->instanceId==0;
                    smartTransientAdapters.push_back(a);
                    out.push_back({nullptr,nullptr,&smartTransientAdapters.back(),placed->guid});
                } else if(closest)out.push_back({nullptr,nullptr,closest});
                break;}
            // SMART_TARGET_GAMEOBJECT_GUID (spawn guid, entry) and
            // SMART_TARGET_GAMEOBJECT_DISTANCE (entry or any, distance): the
            // objects of the creature's own instance.
            case kLocalSmartTargetGameObjectGuid:
                if(content)if(const auto* o=content->gameObject(kLocalInstanceObjectIdBit|r.t1);
                   o&&o->instanceObject&&o->mapId==n.mapId&&!n.instanceId==o->worldObject&&(!r.t2||o->entry==r.t2))out.push_back({nullptr,nullptr,o});
                // in the open world the catalog's placed object of that spawn guid, present now (the generator's
                // world_despawn_spawn: a FORCE_DESPAWN at an open-world spawn standing by default - Rizzle's Guarded Plans).
                if(content&&!n.instanceId)if(const auto* o=content->gameObject(kLocalQuestObjectIdBit|r.t1);
                   o&&!o->instanceObject&&o->mapId==n.mapId&&(!r.t2||o->entry==r.t2)&&
                   !(o->eventId&&!std::binary_search(activeWorldEvents.begin(),activeWorldEvents.end(),o->eventId))&&!worldObjectDespawned(o->id))
                    out.push_back({nullptr,nullptr,o});
                break;
            case kLocalSmartTargetGameObjectDistance:{
                const float maxDist=r.t2?float(r.t2):100.f;
                if(content)for(const auto* o:content->instanceObjectsNear(n.mapId,n.x,n.y,maxDist))
                    if(!n.instanceId==o->worldObject&&(!r.t1||o->entry==r.t1)&&localNpcSharesObjectPhase(n,*o)&&distance2(n.x,n.y,n.z,o->x,o->y,o->z)<=maxDist*maxDist)out.push_back({nullptr,nullptr,o});
                // in the open world the catalog's placed objects present now.
                if(content&&!n.instanceId)for(const auto* o:content->questObjectsNear(n.mapId,n.x,n.y,maxDist))
                    if((!r.t1||o->entry==r.t1)&&distance2(n.x,n.y,n.z,o->x,o->y,o->z)<=maxDist*maxDist&&
                       !(o->eventId&&!std::binary_search(activeWorldEvents.begin(),activeWorldEvents.end(),o->eventId))&&!worldObjectDespawned(o->id))
                        out.push_back({nullptr,nullptr,o});
                // and the summoned objects of the entry in range (the flames a credit marker summoned before).
                if(r.t1)for(const auto& o:transientObjects) {
                    if(o.entry!=r.t1||o.mapId!=n.mapId||o.instanceId!=n.instanceId||distance2(n.x,n.y,n.z,o.x,o.y,o.z)>maxDist*maxDist)continue;
                    if(smartTransientAdapters.size()>=128)smartTransientAdapters.pop_front();
                    LocalGameObject a;a.id=uint32_t(o.guid);a.entry=o.entry;a.displayId=o.displayId;a.mapId=o.mapId;
                    a.x=o.x;a.y=o.y;a.z=o.z;a.orientation=o.orientation;a.scale=o.scale;
                    a.instanceObject=o.instanceId!=0;a.catalogObject=o.instanceId==0;
                    smartTransientAdapters.push_back(a);
                    out.push_back({nullptr,nullptr,&smartTransientAdapters.back(),o.guid});
                }
                break;}
            // ---- 2.37 selectors
            case kLocalSmartTargetStored:
                // GetStoredTargetVector: the guids STORE_TARGET_LIST kept under
                // the id, resolved now (a departed unit is simply gone).
                for(const auto& stored:n.smartStoredTargets)if(stored.first==r.t1)for(const auto guid:stored.second) {
                    if(guid&kLocalStoredObjectBit){if(const auto* o=content?content->gameObject(uint32_t(guid&0xffffffffu)):nullptr)out.push_back({nullptr,nullptr,o});continue;} // F7 a placed object
                    if(auto* p=player(guid,players))out.push_back({p,nullptr});
                    else if(auto* m=npc(guid);m&&!m->npcDespawned)out.push_back({nullptr,m});
                }
                break;
            case kLocalSmartTargetInvokerParty:{
                // The invoking player's party on the same map (includePets: no
                // owned creature is a target here), or the player alone.
                auto* p=player(invoker,players);if(!p)break;
                if(const auto group=partyOf(p->guid)) {
                    for(auto* member:players)if(member&&member->mapId==p->mapId&&member->instanceId==p->instanceId&&partyOf(member->guid)==group)out.push_back({member,nullptr});
                } else out.push_back({p,nullptr});
                break;}
            case kLocalSmartTargetPlayerRange:
                // Unit::IsInRange(minDist, maxDist) with both combat reaches; maxCount resizes at random.
                for(auto* p:players)if(onMap(p)&&npcInRange(n,*p,float(r.t1),float(r.t2)))out.push_back({p,nullptr});
                if(r.t3&&out.size()>r.t3){std::shuffle(out.begin(),out.end(),meleeRandom);out.resize(r.t3);}
                break;
            case kLocalSmartTargetPlayerDistance:
                for(auto* p:players)if(onMap(p)&&distance2(*p,n)<=float(r.t1)*float(r.t1))out.push_back({p,nullptr});
                break;
            case kLocalSmartTargetClosestFriendly:{
                // DoFindClosestFriendlyInRange(maxDist, playerOnly): a living
                // friendly unit other than the creature (the reference keeps
                // the last one its cell walk met; the closest is read here).
                // P14 IsWithinDistInMap(u, maxDist): the range grows by both units' GetObjectSize (UNIT_FIELD_COMBATREACH), so a
                // maxDist of 0 still finds a friend in contact (the Blackhand Dragon Handler's Mend Dragon).
                LocalRealmNpc* bestM=nullptr;LocalRealmPlayer* bestP=nullptr;float bestD=std::numeric_limits<float>::max();
                const float ownSize=localCreatureCombatReach(content->npc(n.entry));
                const auto inRange=[&](float d,float size){const float lim=float(r.t1)+ownSize+size;return d<=lim*lim;};
                if(!r.t2)for(auto& m:npcs)if(&m!=&n&&!m.dead&&m.health&&!m.npcDespawned&&m.mapId==n.mapId&&m.instanceId==n.instanceId&&!m.scriptActorId&&npcFriendly(n,m)) {
                    const float d=distance2(n.x,n.y,n.z,m.x,m.y,m.z);if(d<=bestD&&inRange(d,localCreatureCombatReach(content->npc(m.entry)))){bestM=&m;bestD=d;}
                }
                for(auto* p:players)if(alive(p)&&!npcCanAttack(*p,n)){const float d=distance2(*p,n);if(d<=bestD&&inRange(d,kLocalDefaultCombatReach)){bestP=p;bestM=nullptr;bestD=d;}}
                if(bestP)out.push_back({bestP,nullptr});else if(bestM)out.push_back({nullptr,bestM});
                break;}
            case kLocalSmartTargetLootRecipients:{
                // GetLootRecipientGroup's members, else the recipient (the tagger).
                auto* owner=player(n.lootOwner,players);if(!owner)break;
                if(const auto group=partyOf(owner->guid)) {
                    for(auto* member:players)if(member&&partyOf(member->guid)==group)out.push_back({member,nullptr});
                } else out.push_back({owner,nullptr});
                break;}
            case kLocalSmartTargetFarthest:{
                // SelectTarget(SelectTargetMethod::MinDistance, 0, RangeSelector(maxDist,
                // playerOnly, isInLos, minDist)) at the pin: the threat list sorted by
                // distance ascending and its FRONT taken - the closest unit within
                // [minDist, maxDist] (a maxDist of 0 accepts any distance), in line
                // of sight when asked.
                LocalRealmPlayer* best=nullptr;float bestD=0;
                for(auto* p:threatPlayers(0,r.t2!=0,true)) {
                    if(r.t1&&!npcInRange(n,*p,float(r.t4),float(r.t1)))continue;
                    if(r.t3&&!collision.isInLineOfSight(n.mapId,n.x,n.y,n.z+2,p->x,p->y,p->z+2,false))continue;
                    const float d=distance2(*p,n);if(!best||d<bestD){best=p;bestD=d;}
                }
                if(best)out.push_back({best,nullptr});
                break;}
            case kLocalSmartTargetPlayerWithAura:
                // spellId, negation, distMax, distMin: living players within the
                // range whose HasAura(spell) differs from the negation flag.
                for(auto* p:players)if(alive(p)&&npcInRange(n,*p,float(r.t4),float(r.t3))&&(r.t2!=0)!=playerAuraPresent(*p,r.t1))out.push_back({p,nullptr});
                break;
            // ---- 2.38 selectors
            case kLocalSmartTargetInstanceStorage:{
                // SMART_TARGET_INSTANCE_STORAGE type 1: InstanceScript::GetCreature(index),
                // the creature of the entry the script's object data stores under
                // that index (localInstanceStorage): the living one in the owner's
                // instance (a dead target fails the cast anyway). Type 2 (an object)
                // is not carried.
                if(r.t2!=1)break;
                // P16 every entry of a shared index (localInstanceStorage's following rows).
                for(const auto* s=localInstanceStorage(n.mapId,r.t1);s&&s->mapId==n.mapId&&s->index==r.t1&&out.empty();++s)
                    for(auto& m:npcs)if(m.entry==s->entry&&m.mapId==n.mapId&&m.instanceId==n.instanceId&&!m.npcDespawned&&!m.npcUnsummoned&&!m.dead){out.push_back({nullptr,&m});break;}
                break;}
            case kLocalSmartTargetOwnerOrSummoner:
                // GetCharmerOrOwnerGUID first: the character driving the vehicle (its charmer, Unit::_EnterVehicle's
                // SetCharmedBy on the controlling seat) - the Alliance Steam Tank's Plague Wagon Credit.
                if(n.vehicleId)if(const auto driver=std::find_if(players.begin(),players.end(),[&](const LocalRealmPlayer* p){return p&&p->vehicleGuid==n.guid&&p->vehicleSeat==n.vehicleControllerSeat;});driver!=players.end()){out.push_back({*driver,nullptr});break;}
                // The creature's summoner (TempSummon::GetSummonerUnit).
                if(auto* m=npc(n.npcSummoner);m&&!m->npcUnsummoned)out.push_back({nullptr,m});
                else if(auto* p=player(n.npcSummoner,players))out.push_back({p,nullptr});
                break;
            case kLocalSmartTargetSummonedCreatures:
                // SmartScript's summon list, filtered by entry.
                for(const auto guid:n.smartSummons)if(auto* m=npc(guid);m&&!m->npcUnsummoned&&(!r.t1||m->entry==r.t1))out.push_back({nullptr,m});
                break;
            case kLocalSmartTargetPosition:case kLocalSmartTargetRandomPoint:break; // places, not units
            default:break;
        }
        return out;
    }
    /// Creature selectors: (minDist, maxDist, livingState). SMART_TARGET_CREATURE_RANGE
    /// carries entry, minDist, maxDist, livingState; _DISTANCE entry, dist,
    /// livingState; CLOSEST_CREATURE entry, dist, dead. The generated row
    /// carries all four target parameters (t1..t4) since 2.37.
    std::tuple<float,float,uint32_t> smartTargetParams(const LocalNpcSpellProfile& r) const {
        switch(r.target) {
            case kLocalSmartTargetCreatureRange:return {float(r.t2),float(r.t3),r.t4};
            case kLocalSmartTargetCreatureDistance:return {0.f,float(r.t2),r.t3};
            // GetClosestCreatureWithEntry(entry, dist, alive = !dead): the
            // living state follows the dead flag (2.37 fix: the flag used to
            // select the living).
            case kLocalSmartTargetClosestCreature:return {0.f,r.t2?float(r.t2):100.f,r.t3?2u:1u};
            default:return {0.f,100.f,0u};
        }
    }
    // ------------------------------------------------------------------ actions
    /// 2.50 Unit::HasAuraState for the aura-derived states a creature cast reads
    /// (FROZEN, FAERIE_FIRE): any live aura on the creature whose spell's
    /// SpellInfo::LoadAuraState is that state.
    bool npcHasAuraState(const LocalRealmNpc& n,uint8_t state) const {
        const auto is=[&](uint32_t spellId){const auto* s=spellId?content->spell(spellId):nullptr;return s&&localSpellAuraState(*s)==state;};
        for(const auto& a:n.snares)if(a.remainingMs&&is(a.spellId))return true;
        for(const auto& a:n.controls)if(a.remainingMs&&is(a.spellId))return true;
        for(const auto& a:n.damageAuras)if(a.remainingMs&&is(a.spellId))return true;
        for(const auto& a:n.stormstrikeAuras)if(a.remainingMs&&is(a.spellId))return true;
        for(const auto& b:n.npcBuffs)if((b.remainingMs||b.indefinite)&&is(b.spellId))return true;
        return false;
    }
    /// 3.12 Unit::HasAura on a character for a creature spell's aura check: the
    /// character's own auras, a creature's debuff, or the equip aura of a worn
    /// item. The reference applies an item's ITEM_SPELLTRIGGER_ON_EQUIP spell
    /// while it is worn; the realm applies no equip auras yet, so the worn item
    /// itself stands for the aura it would give (kLocalEquipAuraItems: the
    /// Onyxia Scale Cloak 15138 and its aura 22683).
    static constexpr std::pair<uint32_t,uint32_t> kLocalEquipAuraItems[]={{22683u,15138u}};
    bool playerCarriesAura(const LocalRealmPlayer& p,uint32_t spellId) {
        if(localPlayerHasAura(p,spellId)||npcDebuffPresent(p.guid,spellId))return true;
        for(const auto& [aura,item]:kLocalEquipAuraItems)if(aura==spellId)for(const auto id:p.equipment)if(id==item)return true;
        return false;
    }
    /// SMART_ACTION_CAST / SELF_CAST for one target. Returns 0 = cast started
    /// or landed, 1 = failed (SmartAI retries the row), 2 = skipped (no retry).
    /// 3.03: `smartRange` false is a C++ script's Unit::CastSpell - a target
    /// out of range fails the cast (SPELL_FAILED_OUT_OF_RANGE) without
    /// SmartAI's range mode.
    int smartCastAt(LocalRealmNpc& n,const LocalNpcSpellProfile& r,const LocalSpellDefinition& asProfiled,SmartUnit target,
                    const std::vector<LocalRealmPlayer*>& players,bool silenced,bool stunned,bool smartRange=true) {
        // Unit::CastSpell -> GetSpellForDifficultyFromSpell: the instance's spawn mode picks the variant.
        const auto* variant=n.spawnMode?content->spell(localSpellForDifficulty(asProfiled.id,n.spawnMode)):nullptr;
        const LocalSpellDefinition& d=variant?*variant:asProfiled;
        const auto* def=content->npc(n.entry);if(!def)return 2;
        const uint32_t flags=r.castFlags();
        const bool self=target.m==&n;
        // Scourge Strike's CheckCast: SPELL_FAILED_BAD_TARGETS at a character (or a pet / charm it owns).
        if(d.npcInstakillCreature&&(target.p||target.transientGuid))return 2;
        // If target has the aura, skip.
        if(flags&kLocalSmartCastAuraNotPresent) {
            if(target.p&&npcDebuffPresent(target.p->guid,d.id))return 2;
            if(target.m&&npcBuffPresent(*target.m,d.id))return 2;
        }
        // SMARTCAST_TARGET_POWER_MANA: a target without mana is skipped.
        if(flags&kLocalSmartCastTargetPowerMana) {
            if(target.p&&(target.p->resourceType!=LocalResourceType::Mana||!target.p->mana))return 2;
            if(target.m&&!(target.m->npcManaReady&&target.m->npcMana))return 2;
        }
        // SMARTCAST_INTERRUPT_PREVIOUS: InterruptNonMeleeSpells(false) - the
        // cast bar or (2.41) the channel in progress ends; a missile in flight
        // is no cast any more.
        if(flags&kLocalSmartCastInterruptPrevious){if(n.npcCastingSpellId&&(!n.npcSpellLaunched||n.npcChanneling))npcCancelChannelOrCast(n);}
        const bool combatMove=(flags&kLocalSmartCastCombatMove)!=0;
        // SMART_ACTION_CAST's own range checks come before CastSpell: beyond the
        // maximum a COMBAT_MOVE row chases back to maxRange - 5; inside the
        // minimum any row closes to melee (SetCurrentRangeMode(true, 0)).
        if(target.p) {
            const int rangeStatus=npcSpellRange(n,*def,*target.p,d);
            if(rangeStatus==3)return 2;
            if(rangeStatus==1){if(combatMove)smartSetRangeMode(n,true,d.range-5.f);return 1;}
            if(rangeStatus==2){if(smartRange)smartSetRangeMode(n,true,0.f);return 1;}
        } else if(const auto* v=!target.p&&!target.m&&target.transientGuid?pet(target.transientGuid):nullptr) {
            // an owned creature target: dead or elsewhere is no target, beyond the range too far.
            if(v->dead||!v->health||v->mapId!=n.mapId||v->instanceId!=n.instanceId)return 2;
            const float dist=std::sqrt(distance2(n.x,n.y,n.z,v->x,v->y,v->z));
            const float reach=localCreatureCombatReach(def)+kLocalDefaultCombatReach;
            if(d.range>0&&dist>d.range+reach){if(combatMove)smartSetRangeMode(n,true,d.range-5.f);return 1;}
        } else if(target.m&&!self) {
            const float dist=std::sqrt(distance2(n.x,n.y,n.z,target.m->x,target.m->y,target.m->z));
            const float reach=localCreatureCombatReach(def)+localCreatureCombatReach(content->npc(target.m->entry));
            if(d.range>0&&dist>d.range+reach){if(combatMove)smartSetRangeMode(n,true,d.range-5.f);return 1;}
        }
        // Spell::CheckCast / CheckCasterAuras: SPELL_FAILED_SPELL_IN_PROGRESS is
        // not a failure; a stun, a silence of a silence-prevented spell or a
        // missing cost are. 2.38: a dead caster (the DEATH rows) casts only a
        // triggered spell or one castable while dead (SPELL_FAILED_CASTER_DEAD).
        if(n.npcCastingSpellId&&!(flags&kLocalSmartCastTriggered))return 2;
        const bool triggered=(flags&kLocalSmartCastTriggered)!=0;
        if(n.dead&&!triggered&&!d.npcCastableWhileDead)return 2;
        // P14 F5 a negated near-creature cast condition (kLocalNpcNoNearCasts): the cast fails while a live creature of the entry stands within the yards.
        if(const auto* nn=localNpcNoNearCast(d.id))
            for(const auto& m:npcs)if(m.entry==nn->entry&&!m.dead&&m.health&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==n.mapId&&m.instanceId==n.instanceId&&
                                      distance2(n.x,n.y,n.z,m.x,m.y,m.z)<=float(nn->yards)*float(nn->yards))return 1;
        // P14 F5 a health-percent cast condition on the explicit target (kLocalNpcHpCasts): the cast fails at a unit whose health does not compare.
        if(const auto* hc=localNpcHpCast(d.id)){
            if(target.p&&!localNpcHpCastOk(*hc,target.p->health,target.p->maxHealth))return 1;
            if(target.m&&!localNpcHpCastOk(*hc,target.m->health,target.m->maxHealth))return 1;
        }
        // 2.59: a power stub's untriggered cast fails Spell::CheckPower
        // (SPELL_FAILED_NO_POWER); SmartAI retries the row.
        if(d.npcPowerStub&&!triggered)return 1;
        if(stunned){if(combatMove)smartSetRangeMode(n,false,0.f);return 1;}
        if(silenced&&d.preventionType==kLocalPreventionSilence){if(combatMove)smartSetRangeMode(n,false,0.f);return 1;}
        // Spell::CheckItems for a creature: a MELEE / RANGED class spell of a
        // disarmed attack type is SPELL_FAILED_EQUIPPED_ITEM_CLASS (TRIGGERED_FULL_MASK
        // does not ignore equipped item requirements).
        if(d.sourceDamageClass==2||d.sourceDamageClass==3) {
            uint8_t disarmed=0;for(const auto& b:n.npcBuffs)if(b.remainingMs||b.indefinite)disarmed|=b.disarmMask;
            const uint8_t bit=d.sourceDamageClass==3?4u:d.requiresOffHand?2u:1u;
            if(disarmed&bit){if(combatMove)smartSetRangeMode(n,false,0.f);return 1;}
        }
        // Spell::CheckCast: an untriggered spell of a locked school is
        // SPELL_FAILED_NOT_READY (Creature::IsSpellProhibited).
        if(!triggered&&localNpcSchoolLocked(n,d.schoolMask)){if(combatMove)smartSetRangeMode(n,false,0.f);return 1;}
        // Spell::CheckCast's caster aura states (skipped by a triggered cast,
        // TRIGGERED_IGNORE_CASTER_AURASTATE) and SpellInfo::CheckTarget's
        // TargetAuraState: SPELL_FAILED_*_AURASTATE, which SmartAI retries.
        // HEALTHLESS_20_PERCENT is Unit::HealthBelowPct(20).
        const auto healthless20=[](uint32_t health,uint32_t maxHealth){return uint64_t(health)*100u<uint64_t(maxHealth)*20u;};
        if(!triggered) {
            if(d.npcCasterAuraState==2&&!healthless20(n.health,n.maxHealth))return 1;
            if(d.npcCasterAuraState==1&&!n.npcDefenseReactiveMs)return 1; // 4.1063 SPELL_FAILED_CASTER_AURASTATE
            if(d.npcCasterAuraState==5&&!npcHasAuraState(n,5))return 1; // P14 F5 AURA_STATE_JUDGEMENT: the creature holds a seal (Judgement of Light 20271)
            if(d.npcCasterAuraStateNot&&npcHasAuraState(n,d.npcCasterAuraStateNot))return 1;
        }
        // ConditionMgr's CONDITION_SOURCE_TYPE_SPELL in Spell::CheckCast: a spell whose
        // explicit target must be a player fails at any other unit (SPELL_FAILED_BAD_TARGETS).
        if(localNpcPlayerTargetCast(localDisplaySpellId(d.id))&&!target.p)return 1;
        // or whose explicit target must be a creature of the condition's entries (any creature for entry 0).
        if(localNpcEntryTargetCast(localDisplaySpellId(d.id),target.m?target.m->entry:0u)==2)return 1;
        // Spell::CheckCast's CasterAuraSpell / ExcludeCasterAuraSpell (not for a triggered cast,
        // TRIGGERED_IGNORE_CASTER_AURASTATE) and SpellInfo::CheckTarget's TargetAuraSpell /
        // ExcludeTargetAuraSpell at the explicit target: SPELL_FAILED_*_AURASTATE, which SmartAI retries.
        if(!triggered) {
            if(d.npcCasterAuraSpell&&!npcAuraCount(n,d.npcCasterAuraSpell))return 1;
            if(d.npcExcludeCasterAuraSpell&&npcAuraCount(n,d.npcExcludeCasterAuraSpell))return 1;
        }
        if(d.npcTargetAuraSpell||d.npcExcludeTargetAuraSpell) {
            const auto has=[&](uint32_t s){return target.p?playerCarriesAura(*target.p,s):target.m?npcAuraCount(*target.m,s)>0:npcAuraCount(n,s)>0;};
            if(d.npcTargetAuraSpell&&!has(d.npcTargetAuraSpell))return 1;
            if(d.npcExcludeTargetAuraSpell&&has(d.npcExcludeTargetAuraSpell))return 1;
        }
        if(d.npcTargetAuraState==2) {
            if(target.p&&!healthless20(target.p->health,target.p->maxHealth))return 1;
            if(target.m&&!healthless20(target.m->health,target.m->maxHealth))return 1;
        }
        // Spell::CheckCast on a unit target other than the caster:
        // SPELL_ATTR0_CU_REQ_CASTER_BEHIND_TARGET fails while the target has the
        // caster in its front half (SPELL_FAILED_NOT_BEHIND), and
        // REQ_TARGET_FACING_CASTER while it does not (SPELL_FAILED_NOT_INFRONT);
        // Position::HasInArc(M_PI, caster) from the target's facing.
        if((d.npcRequireBehind||d.npcRequireFacing)&&!self&&(target.p||target.m)) {
            const bool inFront=target.p?localHasInArcPi(target.p->x,target.p->y,target.p->orientation,n.x,n.y)
                                       :localHasInArcPi(target.m->x,target.m->y,target.m->orientation,n.x,n.y);
            if(d.npcRequireBehind&&inFront)return 1;
            if(d.npcRequireFacing&&!inFront)return 1;
        }
        // Spell::CheckCast: a finishing move wants the creature's combo
        // points - on the explicit unit target when the spell needs one
        // (SpellInfo::NeedsExplicitUnitTarget) - unless the cast ignores them
        // (TRIGGERED_IGNORE_COMBO_POINTS): SPELL_FAILED_NO_COMBO_POINTS.
        if(d.npcNeedsComboPoints&&!triggered&&!npcHasComboPointsFor(n,d,target.guid()))return 1;
        const uint32_t cost=(triggered||vehicleCastPaidByHull)?0u:npcSpellCost(n,d); // 4.1812 a hull's ability: its vehicle power pays
        if(!npcCanPay(n,d,cost)){if(combatMove)smartSetRangeMode(n,false,0.f);return 1;}
        // Spell::prepare: a cast that breaks stealth (no
        // SPELL_ATTR1_ALLOW_WHILE_STEALTHED) and is not triggered removes the
        // caster's AURA_INTERRUPT_FLAG_CAST and SPELL_ATTACK auras.
        if(!triggered&&!d.sourceAllowWhileStealthed)npcInterruptBuffs(n,kLocalAuraInterruptCast|kLocalAuraInterruptSpellAttack);
        if(d.npcNextSwing&&target.p) {
            // Spell::prepare puts a next-swing special in CURRENT_MELEE_SPELL.
            n.npcNextSwingSpellId=d.id;n.npcNextSwingTargetGuid=target.p->guid;
            LOG_INFO("[LOCAL_NPC_SPELL] queue npc=",n.guid," entry=",n.entry," spell=",d.id," target=",target.p->guid);
            return 0;
        }
        n.npcCastingSpellId=d.id;n.npcCastTargetGuid=target.guid();
        n.npcCastRemainingMs=triggered?0u:npcModSpellCastTime(n,d);n.npcSpellLaunched=false;n.npcCastManaCost=cost;n.npcChanneling=false;
        n.npcCastTakesCombo=d.npcNeedsComboPoints&&!triggered; // 3.21 Spell::m_needComboPoints
        LOG_INFO("[LOCAL_NPC_SPELL] start npc=",n.guid," entry=",n.entry," spell=",d.id," target=",n.npcCastTargetGuid," castMs=",n.npcCastRemainingMs);
        if(!n.npcCastRemainingMs)npcSpellLaunch(n,players);
        return 0;
    }
    /// 3.25 Unit::ModSpellCastTime for a creature: a MAGIC-class cast (and a
    /// NONE-class one with SPELL_ATTR5_SPELL_HASTE_AFFECTS_PERIODIC) takes
    /// UNIT_MOD_CAST_SPEED - each MOD_CASTING_SPEED_NOT_STACK aura's
    /// ApplyCastTimePercentMod (x 100 / (100 + v) for a haste, x (100 - v) / 100
    /// for a slow) and a script's own value; the other classes keep theirs.
    static float npcCastSpeedFactor(const LocalRealmNpc& n) {
        float factor=n.npcCastSpeedScript;
        for(const auto& b:n.npcBuffs) {
            if(!b.remainingMs&&!b.indefinite)continue; // 4.28 an expired aura no longer applies
            const int32_t v=b.castSpeedPct;
            if(v>0)factor*=100.f/(100.f+float(v));
            else if(v<0)factor*=(100.f-float(v))/100.f;
        }
        return factor;
    }
    /// 3.65 m_modAttackSpeedPct[RANGED_ATTACK]: each MOD_RANGED_HASTE aura's
    /// ApplyAttackTimePercentMod (x 100 / (100 + v) for a haste, x (100 - v) /
    /// 100 for a slow), every one of them (HandleAuraModRangedHaste has no
    /// EXCLUSIVE_SAME_EFFECT check; Frost Fever).
    static float npcRangedAttackSpeedFactor(const LocalRealmNpc& n) {
        float factor=1.f;
        for(const auto& b:n.npcBuffs) {
            if(!b.remainingMs&&!b.indefinite)continue;
            const int32_t v=b.rangedHastePct;
            if(v>0)factor*=100.f/(100.f+float(v));
            else if(v<0)factor*=(100.f-float(std::max(v,-10000)))/100.f;
        }
        return factor;
    }
    static uint32_t npcModSpellCastTime(const LocalRealmNpc& n,const LocalSpellDefinition& d) {
        if(!d.castTimeMs)return 0;
        // Unit::ModSpellCastTime's RANGED class arm: the ranged attack speed.
        if(d.sourceDamageClass==3)return uint32_t(std::clamp(float(d.castTimeMs)*npcRangedAttackSpeedFactor(n),0.f,600000.f));
        if(d.sourceDamageClass!=1&&!(d.sourceDamageClass==0&&d.sourceHasteAffectsPeriodic))return d.castTimeMs;
        return uint32_t(std::clamp(float(d.castTimeMs)*npcCastSpeedFactor(n),0.f,600000.f));
    }
    /// SmartAI::SetCurrentRangeMode.
    void smartSetRangeMode(LocalRealmNpc& n,bool on,float distance){n.npcRangeMode=on;n.npcAttackDistance=std::max(0.f,distance);}
    /// Spell::GetMinMaxRange / CheckRange for the creature against a player: a
    /// SPELL_RANGE_MELEE entry uses the creature's own melee range, as its
    /// white swings do. Any other entry reaches its maximum plus both combat
    /// reaches; its minimum grows by the melee range (SPELL_RANGE_RANGED and
    /// the "npc shooter" rule, minimum <= 6 yd) or by both combat reaches.
    /// 0 = in range, 1 = too far, 2 = too close, 3 = no valid target.
    int npcSpellRange(const LocalRealmNpc& n,const LocalNpcDefinition& def,const LocalRealmPlayer& p,const LocalSpellDefinition& sp) {
        const float reach=localCreatureCombatReach(&def);
        // 2.99: the caster itself (shape 1) as well - Spell::InitExplicitTargets
        // drops a unit target the spell's targets never read, so a self spell
        // cast at the victim (DoCastVictim(Frenzy), SMART_TARGET_VICTIM) is
        // not range-checked against it.
        if(sp.npcTargetShape==1||sp.npcTargetShape==2||sp.npcTargetShape==4||sp.npcTargetShape==5) {
            // Caster-centred: the explicit target is only the range reference of a hostile shape.
            if(n.dead||!n.health||p.dead||!p.health||n.mapId!=p.mapId||n.instanceId!=p.instanceId)return 3;
            return 0;
        }
        if(sp.sourceRangeFlags&1u) {
            if(n.dead||!n.health||n.transportEntry||p.dead||!p.health||p.flight.active||n.mapId!=p.mapId||n.instanceId!=p.instanceId)return 3;
            return localWithinMeleeRange(distance2(p,n),reach,kLocalDefaultCombatReach)?0:1;
        }
        const float extraMin=sp.minRange<=0?0.f:((sp.sourceRangeFlags&2u)||sp.minRange<=6.f)?
            localMeleeRange(reach,kLocalDefaultCombatReach):reach+kLocalDefaultCombatReach;
        const int status=localNpcSpellRangeStatus(n,p,sp,extraMin,reach+kLocalDefaultCombatReach);
        // Spell::CheckCast's SPELL_FAILED_LINE_OF_SIGHT for a unit target (unless SPELL_ATTR2_IGNORE_LINE_OF_SIGHT):
        // SmartAI retries the row and the creature closes in, as for a target out of range.
        if(status==0&&!sp.sourceIgnoreLineOfSight&&!collision.isInLineOfSight(n.mapId,n.x,n.y,n.z+2,p.x,p.y,p.z+2,false))return 1;
        return status;
    }
    uint32_t npcSpellCost(const LocalRealmNpc& n,const LocalSpellDefinition& d) {
        const uint32_t cost=localNpcSpellManaCostScaled(d.npcCostScales,d.spellLevel,n.level,d.mana,d.manaPercent,n.npcMaxMana);
        // SpellInfo::CalcPowerCost: powerCost += CalculatePct(powerCost, the caster's MOD_POWER_COST_SCHOOL_PCT total of the
        // spell's school mask) - for a mana cost (a POWER_HEALTH cost is left alone here).
        if(!cost||d.npcHealthCost)return cost;
        int32_t pct=0;
        for(const auto& b:n.npcBuffs)if((b.remainingMs||b.indefinite)&&b.schoolCostPct&&(b.schoolCostMask&d.schoolMask))pct+=b.schoolCostPct;
        if(!pct)return cost;
        return uint32_t(std::max<int64_t>(0,int64_t(cost)+int64_t(cost)*std::max(-100,pct)/100));
    }
    /// Spell::CheckPower: mana at least the cost; 2.59 POWER_HEALTH health above it.
    static bool npcCanPay(const LocalRealmNpc& n,const LocalSpellDefinition& d,uint32_t cost) {
        if(d.npcEmptyPoolCost)return !cost;
        return d.npcHealthCost?(!cost||n.health>cost):n.npcMana>=cost;
    }
    /// Spell::TakePower: the mana (five-second rule restarts) or the health.
    static void npcPay(LocalRealmNpc& n,const LocalSpellDefinition& d,uint32_t cost) {
        if(!cost)return;
        if(d.npcHealthCost){n.health=n.health>cost?n.health-cost:0u;return;}
        n.npcMana-=cost;n.npcSinceManaUseMs=0;
    }
    /// SmartScript::ProcessAction: runOnce, the chance roll, the invoker, the
    /// targets, the action, then the linked row. Returns false when a cast
    /// failed and the row was rescheduled (RetryLater: no link either).
    bool smartProcessAction(LocalRealmNpc& n,size_t index,const LocalNpcSpellProfile& r,uint64_t invoker,
                            const std::vector<LocalRealmPlayer*>& players,bool silenced,bool stunned,bool fromList,unsigned depth=0,
                            uint32_t var0=0,uint32_t var1=0) {
        if(!fromList)n.npcSpellDoneMask.set(index);
        if(r.chance<100&&meleeRoll(99)>=r.chance)return true;
        if(invoker)n.smartInvoker=invoker;
        const uint64_t lastInvoker=n.smartInvoker;
        auto targets=smartTargets(n,r,lastInvoker,players);
        bool retry=false;
        switch(r.action) {
            case kLocalSmartActionCast:case kLocalSmartActionSelfCast:{
                // P14 F5 Raise Dead 48597 / 48605 (spell_dtk_raise_dead_aura): the aura (1 s) on the nearest dead Drakkari Guardian 26620, whose removal
                // despawns it and summons a Risen Drakkari Warrior 26635 at its spot. GERATEN: SpellRange 13 (anywhere) -> the nearest on the map.
                // R6 F3 Raise Dead 34013 / 34019 (the Scourge necromancers 16873 / 19422: TRIGGER_SPELL at TARGET_UNIT_SRC_AREA_ENTRY, the dead creatures of the implicit-target
                // rows -> 34018 / 33978 SUMMON of 19460 / 19464 at that corpse) and Corpse Explosion 17616 (FORCE_CAST_WITH_VALUE of 61614 at the nearest dead NPC: 61614's damage area
                // at the corpse). GERATEN: the nearest dead creature within 30 yd (15 for the 34019 entries 16871 / 16873 / 16907 / 19422) stands for AC's area selection; the corpse is
                // taken away after 1 s as the Drakkari Guardian's is; the explosion hits the characters hostile to the caster within 8 yd for 61614's 300 (the value override of effect 140 is
                // not read), ~65 %.
                if(r.spellId()==34013u||r.spellId()==34019u||r.spellId()==17616u) {
                    const bool explosion=r.spellId()==17616u;
                    const float range=explosion?30.f:(r.spellId()==34019u?15.f:30.f);
                    LocalRealmNpc* best=nullptr;float bestDist=0.f;
                    for(auto& m:npcs) {
                        if(&m==&n||!m.dead||m.npcDespawned||m.npcUnsummoned||m.npcDespawnPending||m.mapId!=n.mapId||m.instanceId!=n.instanceId)continue;
                        if(r.spellId()==34019u&&m.entry!=16871u&&m.entry!=16873u&&m.entry!=16907u&&m.entry!=19422u)continue;
                        const float dist=distance2(n.x,n.y,n.z,m.x,m.y,m.z);
                        if(dist>range*range)continue;
                        if(!best||dist<bestDist){best=&m;bestDist=dist;}
                    }
                    if(best) {
                        if(explosion) {
                            if(const auto* boom=content->spell(61614u))
                                for(auto* p:players) {
                                    if(!p||p->dead||!p->health||p->mapId!=best->mapId||p->instanceId!=best->instanceId||!npcCanAttack(*p,n))continue;
                                    const float reach=8.f+kLocalDefaultCombatReach;
                                    if(distance2(p->x,p->y,p->z,best->x,best->y,best->z)>reach*reach)continue;
                                    npcSpellHit(n,*p,*boom,players,false,false,1.f,int64_t(300));
                                }
                        } else best->npcRaiseDeadEntry=r.spellId()==34019u?19460u:19464u;
                        best->npcDespawnPending=true;best->npcDespawnDelayMs=1000;best->npcDespawnRespawnSeconds=0;
                    }
                    LOG_INFO("[LOCAL_SMART] corpse cast npc=",n.guid," spell=",r.spellId()," corpse=",best?best->guid:0);
                    break;
                }
                if(r.spellId()==48597u||r.spellId()==48605u) {
                    LocalRealmNpc* best=nullptr;float bestDist=0.f;
                    for(auto& m:npcs) {
                        if(m.entry!=26620u||!m.dead||m.npcDespawned||m.npcUnsummoned||m.npcDespawnPending||m.mapId!=n.mapId||m.instanceId!=n.instanceId)continue;
                        const float dist=distance2(n.x,n.y,n.z,m.x,m.y,m.z);
                        if(!best||dist<bestDist){best=&m;bestDist=dist;}
                    }
                    if(best){best->npcRaiseDeadEntry=26635u;best->npcDespawnPending=true;best->npcDespawnDelayMs=1000;best->npcDespawnRespawnSeconds=0;}
                    LOG_INFO("[LOCAL_SMART] raise dead npc=",n.guid," spell=",r.spellId()," corpse=",best?best->guid:0);
                    break;
                }
                // P20 spell_transform_ghost_visual (instance_scarlet_monastery.cpp: 28443 Transform Ghost, instant, at the caster
                // in High Inquisitor Fairbanks' action list 454205): AfterHit plays SPELL_TRANSFORM_IMPACTKIT 500 at the hit unit
                // (SendPlaySpellVisual to its set); the cast itself goes on below.
                if(r.spellId()==28443u)for(const auto& t:targets)if(t.m&&!t.m->dead)setNotice(kLocalNoticeSpellVisual,t.m->guid,0,500,*t.m);
                // spell_gen_eject_all_passengers (50630, 51254, 68576): AfterHit the hit unit's
                // Vehicle::RemoveAllPassengers - its riders leave their seats.
                if(r.spellId()==50630u||r.spellId()==51254u||r.spellId()==68576u) {
                    for(const auto& t:targets)if(t.m)ejectAllPassengers(*t.m);
                    break;
                }
                // spell_gen_eject_passenger (SCRIPT_EFFECT at the caster): the passenger in seat CalcValue - 1 of the
                // caster's own vehicle kit leaves it (the generator's EJECT_SEAT_SPELLS, admitted at the creature itself).
                if(const int seat=localEjectSeatSpell(r.spellId());seat>=0) {
                    ejectPassengerSeat(n,uint8_t(seat),players);
                    break;
                }
                // World of Shadows (47740) at a character: the imported quest source aura (its PHASE, buffPhaseMask) -
                // Koltira Deathweaver's gossip sends the character back into the phase.
                // any character phase aura at the cast's target (Remulos's Fitful Dream 57413): local_phasing_extras.inc.
                if(smartPhaseAuraCast(n,r.spellId(),targets,nullptr))break;
                // Strip Detect Drakuru at a character (kLocalStripFadeRemovals): its 3 s DUMMY's fade removes the sight
                // aura (spell_linked_spell type 0 at the removal) - the Envision aura ends with the strip.
                if(const auto strip=std::find_if(std::begin(kLocalStripFadeRemovals),std::end(kLocalStripFadeRemovals),
                       [&](const auto& e){return e.strip==r.spellId();});strip!=std::end(kLocalStripFadeRemovals)) {
                    for(const auto& t:targets)if(t.p&&!t.p->dead&&t.p->health)for(auto& a:t.p->statAuras)
                        if(a.spellId==strip->envision&&a.remainingMs>strip->durationMs)a.remainingMs=strip->durationMs;
                    LOG_INFO("[LOCAL_SMART] strip npc=",n.guid," spell=",r.spellId()," envision=",strip->envision," targets=",targets.size());
                    break;
                }
                // P14 a buff the character holds as its own imported aura (kLocalNpcPlayerBuffCasts: water breathing, water walking).
                if(std::find(std::begin(kLocalNpcPlayerBuffCasts),std::end(kLocalNpcPlayerBuffCasts),r.spellId())!=std::end(kLocalNpcPlayerBuffCasts)) {
                    size_t applied=0;
                    if(const auto* aura=content->spell(r.spellId()))for(const auto& t:targets)
                        if(t.p&&!t.p->dead&&t.p->health&&localApplyItemTriggeredAura(*t.p,*content,*aura,n.guid)){stats(*t.p,*content,false);++applied;}
                    LOG_INFO("[LOCAL_SMART] player buff npc=",n.guid," spell=",r.spellId()," targets=",targets.size()," applied=",applied);
                    break;
                }
                // P14 F5r5 an ally-area character buff (kLocalAllyBuffCasts: Warchief's Blessing 16609): the Horde characters within its radius of the caster that
                // pass the reputation and level rows. GERATEN: the radius test is a 3D distance without line of sight (a self-centred area of 100 yd), the Horde
                // team is read from the race (orc, undead, tauren, troll, blood elf).
                if(const auto ab=std::find_if(std::begin(kLocalAllyBuffCasts),std::end(kLocalAllyBuffCasts),[&](const auto& e){return e.spell==r.spellId();});ab!=std::end(kLocalAllyBuffCasts)) {
                    size_t applied=0;
                    if(const auto* aura=content->spell(ab->spell))for(auto* p:players) {
                        if(!p||p->dead||!p->health||p->mapId!=n.mapId||p->instanceId!=n.instanceId||p->level>ab->maxLevel)continue;
                        const bool horde=p->race==2||p->race==5||p->race==6||p->race==8||p->race==10;
                        if(horde!=ab->horde||localReputationRank(*p,ab->faction)<ab->minRank||distance2(p->x,p->y,p->z,n.x,n.y,n.z)>ab->radius*ab->radius)continue;
                        if(localApplyItemTriggeredAura(*p,*content,*aura,n.guid)){stats(*p,*content,false);++applied;}
                    }
                    LOG_INFO("[LOCAL_SMART] ally buff npc=",n.guid," spell=",r.spellId()," applied=",applied);
                    break;
                }
                // a zone-wide character buff (kLocalZoneBuffCasts: Rallying Cry of the Dragonslayer): every living
                // character of the zone on the caster's map, the level cap's above-63 holders left out (their aura lasts 1 ms).
                if(const auto zb=std::find_if(std::begin(kLocalZoneBuffCasts),std::end(kLocalZoneBuffCasts),
                       [&](const auto& e){return e.spell==r.spellId();});zb!=std::end(kLocalZoneBuffCasts)) {
                    const uint32_t zone=n.mapId==1?zb->kalimdorZone:zb->zone;size_t applied=0;
                    if(const auto* aura=content->spell(zb->spell))for(auto* p:players)
                        if(p&&!p->dead&&p->health&&p->mapId==n.mapId&&p->instanceId==n.instanceId&&p->zoneId==zone&&p->level<=zb->maxLevel&&
                           localApplyItemTriggeredAura(*p,*content,*aura,n.guid)) {
                            // spell_gen_disabled_above_63: amount x the holder's level / 60 (the import's RealPointsPerLevel).
                            for(auto& a:p->statAuras)if(a.spellId==zb->spell&&a.casterGuid==n.guid)a.casterLevel=uint8_t(std::min<unsigned>(p->level,100));
                            stats(*p,*content,false);++applied;
                        }
                    LOG_INFO("[LOCAL_SMART] zone buff npc=",n.guid," spell=",r.spellId()," zone=",zone," applied=",applied);
                    break;
                }
                const auto* d=npcResolveSpell(r.spellId());
                if(targets.empty()||!npcSpellUsable(d))break;
                if(r.a4&&targets.size()>r.a4){std::shuffle(targets.begin(),targets.end(),meleeRandom);targets.resize(r.a4);}
                bool failed=false,succeeded=false;
                for(const auto& t:targets) {
                    // SMARTCAST_THREATLIST_NOT_SINGLE: a singleton threat list cancels the row.
                    if((r.castFlags()&kLocalSmartCastThreatListNotSingle)&&std::count_if(n.threat.begin(),n.threat.end(),[](const auto& e){return e.guid!=0;})<=1)break;
                    const int result=smartCastAt(n,r,*d,t,players,silenced,stunned);
                    if(result==1)failed=true;else if(result==0)succeeded=true;
                    if(result==0&&n.npcCastingSpellId&&!(r.castFlags()&kLocalSmartCastTriggered))break; // one cast bar at a time
                }
                if(failed&&!succeeded)retry=true;
                break;}
            case kLocalSmartActionSummonGo:smartSummonObject(n,r,targets,players);break;
            case kLocalSmartActionSummonGameObjectGroup: // P14 WorldObject::SummonGameObjectGroup of the creature: its own objects
                for(const auto& m:kLocalGoSummonGroups)if(m.summoner==(n.entry|kLocalCreatureGoGroupBit)&&m.group==r.a1)
                    summonObject(n,m.entry,m.x,m.y,m.z,m.o,smartObjectDespawnMs(m.respawnSec),true,0,0,players);
                LOG_INFO("[LOCAL_SMART] summon object group npc=",n.guid," group=",r.a1);
                break;
            case kLocalSmartActionSummonCreatureGroup:smartSummonCreatureGroup(n,r,lastInvoker,players);break;
            case kLocalSmartActionInvokerCast:{
                // P15 spell_pilgrims_bounty_turkey_tracker: the Wild Turkey's death cast of Turkey Tracker 62014 at its killer
                // (turkeyTrackerHit) - the 40th stack casts Turkinator Credit 62021 and the aura goes.
                // P14 F5 spell_kiljaeden_sinister_reflection_clone (Sinister Reflection Clone 45785): the summoned reflection is the nearest unit of the
                // invoker's area, whose AI SetData(1, the invoker's class) picks the class rows (GERATEN: see CLASS_DATA_CASTS in the generator).
                if(r.spellId()==kLocalSinisterReflectionClone){if(auto* inv=player(lastInvoker,players);inv&&!inv->dead)smartSetData(n,1u,inv->classId,inv->guid,players);break;}
                if(r.spellId()==kLocalTurkeyTrackerSpell){if(auto* inv=player(lastInvoker,players);inv&&!inv->dead&&inv->health)turkeyTrackerHit(*inv);break;}
                // SMART_ACTION_INVOKER_CAST: the last invoker casts the spell
                // at the targets. A player invoker's utility spell (kill credit,
                // item, taxi, force cast) lands on its player targets - a
                // creature or a cosmetic spell takes nothing from it; a creature
                // invoker casts as any creature caster would.
                // a quest aura the character casts at itself (kLocalPlayerQuestAuraCasts): the imported aura
                // (Rainspeaker Treasures: See Invisibility 52214 - its detection and treasure ping) on the invoker.
                if(std::find(std::begin(kLocalPlayerQuestAuraCasts),std::end(kLocalPlayerQuestAuraCasts),r.spellId())!=std::end(kLocalPlayerQuestAuraCasts)) {
                    if(auto* inv=player(lastInvoker,players);inv&&!inv->dead&&inv->health)if(const auto* aura=content->spell(r.spellId())) {
                        const bool applied=localApplyItemTriggeredAura(*inv,*content,*aura,inv->guid);
                        if(applied)stats(*inv,*content,false);
                        LOG_INFO("[LOCAL_SMART] quest aura npc=",n.guid," spell=",r.spellId()," invoker=",inv->guid," applied=",applied?1:0);
                    }
                    break;
                }
                // an invoker cast conditioned on a quest taken (kLocalPlayerQuestTakenAuraCasts: Understanding Ravenspeech
                // 37466 - CONDITION_QUESTTAKEN 10607): the invoker holding the quest gets the triggered aura (37642); else nothing.
                if(const auto qc=std::find_if(std::begin(kLocalPlayerQuestTakenAuraCasts),std::end(kLocalPlayerQuestTakenAuraCasts),
                       [&](const auto& e){return e.spell==r.spellId();});qc!=std::end(kLocalPlayerQuestTakenAuraCasts)) {
                    if(auto* inv=player(lastInvoker,players);inv&&!inv->dead&&inv->health) {
                        LocalGossipCondition g;g.type=9;g.value1=qc->quest;g.value2=0;g.value3=0;g.negative=false;
                        const bool taken=gossipConditionHolds(*inv,n,g);
                        bool applied=false;
                        if(taken)if(const auto* aura=content->spell(qc->aura))applied=localApplyItemTriggeredAura(*inv,*content,*aura,inv->guid);
                        LOG_INFO("[LOCAL_SMART] quest-taken aura npc=",n.guid," spell=",r.spellId()," invoker=",inv->guid," taken=",taken?1:0," applied=",applied?1:0);
                    }
                    break;
                }
                // P14 F7r5 a stat aura at the invoker's party (Spirit of Zandalar 24425, TARGET_UNIT_SRC_AREA_PARTY around the character): every member of its
                // party on its map takes the imported aura (the invoker alone without a party).
                // GERATEN: the effect radius (SpellRadius 12) is read as the whole map; a member out of reach in AC would not be buffed.
                if(localInvokerPartyAuraCast(r.spellId())) {
                    if(auto* inv=player(lastInvoker,players);inv&&!inv->dead&&inv->health)if(const auto* aura=content->spell(r.spellId())) {
                        std::vector<LocalRealmPlayer*> receivers;
                        if(const auto group=partyOf(inv->guid)) {
                            for(auto* m:players)if(m&&!m->dead&&m->health&&m->mapId==inv->mapId&&m->instanceId==inv->instanceId&&partyOf(m->guid)==group)receivers.push_back(m);
                        } else receivers.push_back(inv);
                        for(auto* m:receivers) {
                            const bool applied=localApplyItemTriggeredAura(*m,*content,*aura,inv->guid);
                            if(applied)stats(*m,*content,false);
                            LOG_INFO("[LOCAL_SMART] party aura npc=",n.guid," spell=",r.spellId()," invoker=",inv->guid," member=",m->guid," applied=",applied?1:0);
                        }
                    }
                    break;
                }
                // a character phase aura the invoker casts (On the Other Side 61611 at itself): local_phasing_extras.inc.
                if(auto* inv=player(lastInvoker,players);inv&&smartPhaseAuraCast(n,r.spellId(),targets,inv))break;
                const auto* d=npcResolveSpell(r.spellId());
                if(targets.empty()||!npcSpellUsable(d)||!lastInvoker)break;
                if(r.a4&&targets.size()>r.a4){std::shuffle(targets.begin(),targets.end(),meleeRandom);targets.resize(r.a4);}
                if(auto* inv=player(lastInvoker,players)) {
                    if(!inv->dead&&inv->health&&d->npcSummonEntry) { // 4.1150; 4.1151 at the first target's spot
                        const auto& t=targets.front();float at[3]={t.p?t.p->x:t.m?t.m->x:t.g?t.g->x:inv->x,t.p?t.p->y:t.m?t.m->y:t.g?t.g->y:inv->y,t.p?t.p->z:t.m?t.m->z:t.g?t.g->z:inv->z};
                        // F8 the explicit target's facing for the TARGET_DEST_TARGET_* destinations (Summon Wyrmrest Defender 49207 at the character).
                        playerSpellSummon(*inv,*d,players,at,t.p?t.p->orientation:t.m?t.m->orientation:inv->orientation);
                        // P14 F7r5 the DUMMY beside the summon at the explicit target (Gift of the Lich King 58915): Spell::DoAllEffectOnTarget reached the creature,
                        // so CreatureAI::SpellHit runs there with the character as caster - the Lordaeron Footsoldier's SPELLHIT row (kill credit, despawn).
                        if(localInvokerHitDummySummon(d->id))for(const auto& hit:targets)if(hit.m&&!hit.m->dead)smartFireEvents(*hit.m,kLocalSmartEventSpellHit,inv->guid,players,d->id,d->schoolMask);
                        break;
                    }
                    // P14 F7r5 Consume Minions 58919 cast by the character at the creature (HEAL_PCT + ENERGIZE_PCT at TARGET_UNIT_CASTER = the character,
                    // INSTAKILL at TARGET_UNIT_TARGET_ANY = the creature): the character heals and gains mana by the spell's percentages (npcSpellExtras'
                    // player arms, the self-shape amounts read as the character's), the creature the row names dies (Unit::Kill by the character).
                    // GERATEN: npcKillSelf kills it without a character killer - no loot, experience or kill credit follows (the minion is a quest-less summon).
                    if(d->npcInstakillTarget&&(d->npcHealPct.set||d->npcEnergizePct.set)&&!inv->dead&&inv->health) {
                        LocalSpellDefinition asCharacter=*d;
                        if(d->npcHealPct.set)asCharacter.npcPlayerHealPct=uint8_t(std::clamp(npcEffectAmount(n,*d,d->npcHealPct),0,100));
                        if(d->npcEnergizePct.set)asCharacter.npcPlayerEnergizePct=uint8_t(std::clamp(npcEffectAmount(n,*d,d->npcEnergizePct),0,100));
                        asCharacter.npcInstakillTarget=false;
                        npcSpellExtras(n,asCharacter,*inv,players);
                        for(const auto& t:targets)if(t.m&&!t.m->dead&&t.m->health&&t.m->mapId==inv->mapId&&t.m->instanceId==inv->instanceId) {
                            setNotice(kLocalNoticeInstakillLog,t.m->guid,inv->guid,d->id,*inv);
                            npcKillSelf(*t.m,players);
                        }
                        LOG_INFO("[LOCAL_SMART] invoker consume npc=",n.guid," invoker=",inv->guid," spell=",d->id);
                        break;
                    }
                    // F4 round 6 Haleh's Will 17168: the invoker's own periodic trigger of the teleport 17167 (10 s). GERATEN: npcAuraApply puts the creature's aura
                    // on the character (the knock-up and the feather fall are not kept); the tick casts 17167 at it.
                    if(d->id==17168u&&d->npcPeriodicTriggerSpellId&&!inv->dead&&inv->health) {
                        npcAuraApply(n,*inv,*d,players,false,false);
                        LOG_INFO("[LOCAL_SMART] invoker periodic teleport npc=",n.guid," invoker=",inv->guid," spell=",d->id);
                        break;
                    }
                    // P14 F7r6 Dummy Stun 41528 the invoker casts at itself (Overlord Mor'ghor's list 2313900): the row owner's stun aura on the character,
                    // until Yarzill's removal rows end it. GERATEN: Mor'ghor is the caster here (AC: the character), so the hostile stand counts.
                    if(std::find(std::begin(kLocalInvokerSelfAuraCasts),std::end(kLocalInvokerSelfAuraCasts),d->id)!=std::end(kLocalInvokerSelfAuraCasts)&&!inv->dead&&inv->health) {
                        for(const auto& t:targets)if(t.p==inv)npcAuraApply(n,*inv,*d,players,false,false);
                        LOG_INFO("[LOCAL_SMART] invoker self aura npc=",n.guid," invoker=",inv->guid," spell=",d->id);
                        break;
                    }
                    // R6 F8 a lone MOD_STUN at the caster the invoker casts at the characters of its targets (npcSelfControl 1: Akama's Feign Death 37493 at the
                    // stored characters of his quest-reward list): Unit::AddAura holds each character by it - the stun as a hostile control aura lands
                    // (npcPlayerControl 1, as the creature's own cast of Exhaustion 35492 below). GERATEN: no dead look.
                    if(d->npcSelfControl==1&&!d->npcPlayerControl&&!d->npcSummonEntry) {
                        LocalSpellDefinition asControl=*d;asControl.npcPlayerControl=1;asControl.npcPositive=false;
                        for(const auto& t:targets)if(t.p&&!t.p->dead&&t.p->health&&t.p->mapId==inv->mapId&&t.p->instanceId==inv->instanceId)
                            npcAuraApply(n,*t.p,asControl,players,false,false);
                        LOG_INFO("[LOCAL_SMART] invoker self stun npc=",n.guid," invoker=",inv->guid," spell=",d->id);
                        break;
                    }
                    // F8 a FORCE_REACTION aura the invoker casts at itself (the Lithe Stalker's Force Scourge Reputation 58117 on its passenger,
                    // Myranda's Scarlet Illusion 17961): the creature's own aura on the character, whose forced ranks localPlayerForcedRank reads.
                    if(d->npcForcedReactionCount&&!d->npcSummonEntry&&!inv->dead&&inv->health) {
                        for(const auto& t:targets)if(t.p==inv)npcAuraApply(n,*inv,*d,players,false,false);
                        LOG_INFO("[LOCAL_SMART] invoker forced reaction npc=",n.guid," invoker=",inv->guid," spell=",d->id);
                        break;
                    }
                    if(inv->dead||!inv->health||!(d->npcUtility||d->npcAreaKillCredit||d->npcSelfKillCredit||d->npcClearQuestCount||d->npcLearnSpellCount||d->npcEntryKill||d->npcMovement==kLocalNpcMoveTeleport))break;
                    // the character's INSTAKILL of the entries around it (Towers of Certain Doom's 43072): Unit::Kill.
                    if(d->npcEntryKill)if(const auto* list=localNpcEntryHitDummies(d->id)) {
                        std::vector<uint64_t> doomed;
                        for(const auto& e:*list)if(e.mode!=2)for(const auto& m:npcs)if(!m.dead&&m.health&&!m.npcDespawned&&m.mapId==inv->mapId&&m.instanceId==inv->instanceId&&
                            std::find(e.entries.begin(),e.entries.end(),m.entry)!=e.entries.end()&&std::hypot(m.x-inv->x,m.y-inv->y)<=e.yards&&
                            std::find(doomed.begin(),doomed.end(),m.guid)==doomed.end())doomed.push_back(m.guid);
                        for(const auto guid:doomed)if(auto* m=npc(guid);m&&!m->dead){setNotice(kLocalNoticeInstakillLog,m->guid,inv->guid,d->id,*inv);npcKillSelf(*m,players);} // P20 LAN272 SMSG_SPELLINSTAKILLLOG
                        LOG_INFO("[LOCAL_SMART] invoker entry kill npc=",n.guid," invoker=",inv->guid," spell=",d->id," killed=",doomed.size());
                    }
                    // EffectTeleportUnits on the caster: the invoker itself to the
                    // spell_target_position row (same map), once per cast.
                    if(d->npcMovement==kLocalNpcMoveTeleport)npcTeleportPlayerTo(n,*d,*inv);
                    // 2.77: the player's own kill credit on itself, once per cast.
                    if(d->npcSelfKillCredit)npcKillCredit(*inv,d->npcSelfKillCredit);
                    npcClearQuests(*inv,*d); // 4.1414
                    // Spell::EffectLearnSpell at the explicit target: each player target learns the recipe.
                    if(d->npcLearnSpellCount)for(const auto& t:targets)if(t.p&&!t.p->dead&&t.p->health&&t.p->mapId==inv->mapId&&t.p->instanceId==inv->instanceId)
                        npcLearnSpells(*t.p,*d);
                    // 2.76: the player's own area credit around it, once per cast.
                    if(d->npcAreaKillCredit)npcAreaKillCreditAt(inv->x,inv->y,inv->z,inv->mapId,inv->instanceId,*d,players);
                    if(!d->npcUtility)break;
                    for(const auto& t:targets) {
                        if(!t.p||t.p->dead||!t.p->health||t.p->mapId!=inv->mapId||t.p->instanceId!=inv->instanceId)continue;
                        if((r.castFlags()&kLocalSmartCastAuraNotPresent)&&npcDebuffPresent(t.p->guid,d->id))continue;
                        LOG_INFO("[LOCAL_SMART] invokercast npc=",n.guid," invoker=",inv->guid," spell=",d->id," target=",t.p->guid);
                        npcSpellExtras(n,*d,*t.p,players);
                    }
                } else if(auto* inv=npc(lastInvoker);inv&&!inv->npcUnsummoned&&!inv->dead) {
                    auto castRow=r;castRow.action=kLocalSmartActionCast;castRow.a4=0;
                    for(const auto& t:targets) {
                        const int result=smartCastAt(*inv,castRow,*d,t,players,silenced,stunned);
                        if(result==0&&inv->npcCastingSpellId&&!(r.castFlags()&kLocalSmartCastTriggered))break;
                    }
                }
                break;}
            case kLocalSmartActionAutoAttack:n.npcAutoAttack=r.a1!=0;break;
            case kLocalSmartActionCombatMove:n.npcCombatMove=r.a1!=0;break;
            case kLocalSmartActionSetPhase:smartSetPhase(n,r.a1,players);break;
            case kLocalSmartActionIncPhase:{uint32_t phase=std::min<uint32_t>(12,n.smartPhase+r.a1);phase=r.a2>=phase?0:phase-r.a2;smartSetPhase(n,phase,players);break;}
            case kLocalSmartActionRandomPhase:{uint32_t options[4]={r.a1,r.a2,r.a3,r.a4};std::vector<uint32_t> valid;for(auto o:options)if(o)valid.push_back(o);if(!valid.empty())smartSetPhase(n,valid[meleeRoll(uint32_t(valid.size()-1))],players);break;}
            case kLocalSmartActionRandomPhaseRange:smartSetPhase(n,smartRoll(r.a1,r.a2),players);break;
            case kLocalSmartActionEvade:
                // SMART_ACTION_EVADE: EnterEvadeMode on each creature target (a character is skipped); the
                // creature itself for SMART_TARGET_SELF, as before.
                if(r.target==kLocalSmartTargetSelf){n.smartEvadeRequested=true;break;}
                for(const auto& t:targets)if(t.m&&!t.m->dead)t.m->smartEvadeRequested=true;
                break;
            case kLocalSmartActionRemoveAuras:
                for(const auto& t:targets) {
                    // 2.80: spell 0 is Unit::RemoveAllAuras on the creature: its
                    // buffs, the characters' controls, slows and damage over time.
                    if(t.m&&!r.a1){npcClearBuffs(*t.m);t.m->controls.clear();t.m->snares.clear();t.m->damageAuras.clear();t.m->stormstrikeAuras.clear();
                        LOG_INFO("[LOCAL_SMART] remove all auras npc=",t.m->guid);continue;}
                    if(!r.a1)continue;
                    if(t.m){LOG_INFO("[LOCAL_SMART] remove aura npc=",t.m->guid," spell=",r.a1," by=",n.guid," row=",r.row);npcEraseBuffs(*t.m,[&](const auto& b){return b.spellId==r.a1;});}
                    // P14 the vehicle's CONTROL_VEHICLE aura of its ride spell (AuraEffect::HandleAuraControlVehicle's removal:
                    // Unit::_ExitVehicle for its caster) - Illidan Stormrage 32588's death takes Echoes from the Past 61623 off
                    // Prince Arthas Menethil 32326 and its rider leaves (pendingVehicleEjects, settlePendingScriptKills).
                    if(t.m&&t.m->vehicleId&&!t.m->dead&&vehicleRideSpell(*t.m)==r.a1&&
                       std::any_of(players.begin(),players.end(),[&](const LocalRealmPlayer* q){return q&&q->vehicleGuid==t.m->guid;}))
                        pendingVehicleEjects.push_back(t.m->guid);
                    if(t.p)removePlayerPhaseAura(*t.p,r.a1); // 4.1451 a held phase aura leaves the character
                    if(t.p)std::erase_if(npcPeriodic,[&](const auto& a){const bool gone=a.target==t.p->guid&&a.spell==r.a1;if(gone){npcControlEnded(a,t.p);npcAuraRemoved(a);}return gone;});
                    // Unit::RemoveAurasDueToSpell on the character also takes its own stat auras of the spell
                    // (the Dalaran disguises 70971 / 70973 the quest-end rows remove).
                    if(t.p&&std::erase_if(t.p->statAuras,[&](const LocalStatAura& a){return a.spellId==r.a1;}))stats(*t.p,*content,false);
                }
                break;
            case kLocalSmartActionZoneUnderAttack:{
                // Creature::SendZoneUnderAttackMessage: for the first unit target that is (or is owned by) a
                // character, SMSG_ZONE_UNDER_ATTACK with the creature's area to every character of the other team
                // (WorldSessionMgr::SendGlobalMessage). The creature's area is the attacker's own (the realm keeps
                // the characters' areas, playerAreas).
                for(const auto& t:targets) {
                    const LocalRealmPlayer* attacker=t.p;
                    if(!attacker&&t.m&&t.m->npcSummoner)attacker=player(t.m->npcSummoner,players);
                    if(!attacker)continue;
                    const auto at=playerAreas.find(attacker->guid);
                    const uint32_t area=at!=playerAreas.end()?at->second.second:0u;
                    const auto alliance=[](const LocalRealmPlayer& q){return q.race&&(kLocalRaceMaskAlliance&(1u<<(q.race-1u)));};
                    if(area)for(const auto* viewer:players)if(viewer&&alliance(*viewer)!=alliance(*attacker))
                        appendNpcDialogue(n.guid,*viewer,viewer->mapId,viewer->instanceId,std::string(),kLocalDialogueZoneUnderAttack,area);
                    LOG_INFO("[LOCAL_SMART] zone under attack npc=",n.guid," attacker=",attacker->guid," area=",area);
                    break;
                }
                break;}
            case kLocalSmartActionCallForHelp:if(r.target==kLocalSmartTargetNone)break; // 4.1315 no target: nobody
                if(r.target==kLocalSmartTargetSelf){n.smartCallForHelpRange=float(r.a1);n.smartCallForHelpEmote=r.a2!=0;break;}
                // P15 the creature targets each call for help at once (SmartScript: target->CallForHelp(range) per target) -
                // Demetria's Scarlet Troopers within 200 yd, each calling its own within 20 yd.
                for(const auto& t:targets)if(t.m&&!t.m->dead){t.m->smartCallForHelpRange=float(r.a1);t.m->smartCallForHelpEmote=r.a2!=0;smartCallForHelp(*t.m,players);}
                break;
            case kLocalSmartActionAttackStart:
                if(!targets.empty()) {
                    const auto& t=targets[meleeRoll(uint32_t(targets.size()-1))];
                    if(t.p&&!n.targetGuid&&npcCanAttack(*t.p,n)){addThreat(n,t.p->guid,1);n.targetGuid=t.p->guid;}
                    // 2.76: a creature target - SmartAI::AttackStart on a creature.
                    else if(t.m&&t.m!=&n&&!n.targetGuid)npcAttackCreature(n,*t.m,players);
                }
                break;
            case kLocalSmartActionTimedList:{
                // SmartAI::SetScript9 on each creature target (2.39), else the
                // creature itself; a running list is kept unless the call allows an
                // override. 4.1066 from within a list only another creature's script
                // takes it (isProcessingTimedActionList refuses the caller's own).
                const auto list=localNpcSmartList(r.a1);
                const auto start=[&](LocalRealmNpc& m){
                    if(fromList&&&m==&n)return;
                    if(m.smartListId&&!r.a3)return;
                    // SetScript9 of a list without rows: mTimedActionList cleared, nothing started.
                    if(list.first==list.second){m.smartListId=0;m.smartListIndex=0;return;}
                    if(!m.npcSpellTimerInitialized&&smartRowsUsable(m))smartEnsureInit(m,players);
                    m.smartListId=r.a1;m.smartListIndex=0;m.smartListTimerType=uint8_t(std::min<uint32_t>(r.a2,2));
                    m.smartListTimer=smartRoll(list.first->p1,list.first->p2);m.smartInvoker=lastInvoker;};
                if(r.target==kLocalSmartTargetSelf||r.target==kLocalSmartTargetNone)start(n);
                else for(const auto& t:targets)if(t.m&&!t.m->dead)start(*t.m);
                break;}
            case kLocalSmartActionInterrupt:
                for(const auto& t:targets) {
                    if(t.m==&n){if(n.npcCastingSpellId&&(!n.npcSpellLaunched||n.npcChanneling)&&(!r.a2||n.npcCastingSpellId==r.a2))npcCancelChannelOrCast(n);}
                    else if(t.p&&t.p->castingSpellId&&(!r.a2||t.p->castingSpellId==r.a2))clearCast(*t.p,LocalCastStatus::Interrupted);
                }
                break;
            // ---- 2.37 actions
            case kLocalSmartActionTalk:smartTalk(n,r,targets,lastInvoker,players);break;
            // SMART_ACTION_SIMPLE_TALK: each creature target speaks the group
            // (no text timer); a player target's addon message shows nothing.
            // SMART_ACTION_TELEPORT: a player to the row position on the
            // map (the generator keeps it on the owner's map), a creature at once.
            case kLocalSmartActionGameEventStart:startScriptWorldEvent(r.a1);break; // 4.1308
            // F8 SMART_ACTION_WORLD_SCRIPT: sWorldState->HandleExternalEvent(eventId, param) - A'dal's Song of Battle (local_outdoor_pvp.inc).
            case kLocalSmartActionWorldScript:adalSongStart(r.a1,players);break;
            case kLocalSmartActionFall:
                // MotionMaster::MoveFall: each creature target to the ground straight below (the first static hit
                // within 200 yd; none found - no collision there - it stays).
                for(const auto& t:targets)if(t.m&&!t.m->dead) {
                    const float hit=collision.firstHitDistance(t.m->mapId,t.m->x,t.m->y,t.m->z+0.5f,t.m->x,t.m->y,t.m->z-200.f,false);
                    if(hit<200.f)npcMovePoint(*t.m,0xFFFFFFFFu,t.m->x,t.m->y,t.m->z+0.5f-hit);
                }
                break;
            case kLocalSmartActionRiseUp:npcMovePoint(n,0xFFFFFEu,n.x,n.y,n.z+float(r.a1));break; // 4.1312 SMART_RANDOM_POINT
            case kLocalSmartActionGameEventStop:stopScriptWorldEvent(r.a1);break;
            // SMART_ACTION_SPAWN_SPAWNGROUP (Map::SpawnGroupSpawn): the manual group becomes active on the map - its
            // creatures stream in with their region like any spawn (regions(): a member of an inactive group stays away,
            // GridObjectLoader's IsSpawnGroupActive). ignoreRespawn / force: the members come back fresh.
            case kLocalSmartActionSpawnSpawnGroup:
                if(!n.instanceId){activeSpawnGroups.insert(r.a1);LOG_INFO("[LOCAL_SMART] spawn group npc=",n.guid," group=",r.a1);}
                break;
            // SMART_ACTION_DESPAWN_SPAWNGROUP (Map::SpawnGroupDespawn): inactive again, every member present leaves
            // (AddObjectToRemoveList); respawn times are not kept for them locally.
            case kLocalSmartActionDespawnSpawnGroup:
                if(!n.instanceId) {
                    activeSpawnGroups.erase(r.a1);
                    for(auto& m:npcs)if(!m.instanceId&&m.spawnId&&!m.npcSummonType&&localNpcSpawnGroup(m.spawnId)==r.a1){m.npcDespawnPending=true;m.npcDespawnDelayMs=1;}
                    LOG_INFO("[LOCAL_SMART] despawn group npc=",n.guid," group=",r.a1);
                }
                break;
            case kLocalSmartActionTeleport:
                for(const auto& t:targets) {
                    if(t.p&&!t.p->dead&&t.p->mapId==r.a1&&!t.p->flight.active) {
                        t.p->x=r.x;t.p->y=r.y;t.p->z=r.z;t.p->orientation=r.o;t.p->transportEntry=0;t.p->portalCooldown=2;++t.p->positionRevision;finishLocalTeleport(*t.p,*content);
                        LOG_INFO("[LOCAL_SMART] teleport npc=",n.guid," target=",t.p->guid," map=",r.a1);
                    } else if(t.m&&!t.m->dead){t.m->x=r.x;t.m->y=r.y;t.m->z=r.z;t.m->orientation=r.o;}
                }
                break;
            // SMART_ACTION_RESPAWN_TARGET: Creature::Respawn - a dead or
            // despawned creature (not a summon) respawns at its next update.
            case kLocalSmartActionRespawnTarget:
                for(const auto& t:targets)if(t.m&&t.m->dead&&!t.m->npcSummonType)t.m->respawnTimer=0.f;
                smartObjectRespawn(n.instanceId,targets); // 3.29 the instance chests among them
                // F8 GameObject::SetRespawnTime(goRespawnTime) of a summoned object (not spawned by default): GameObject::Update deletes it when
                // the timer ends, the timer replacing the summon duration; 0 switches the timer off (the object stays).
                for(const auto& t:targets)if(t.transientGuid)for(auto& o:transientObjects)if(o.guid==t.transientGuid) {
                    o.timed=r.a1!=0;o.remainingMs=r.a1?uint32_t(std::min<uint64_t>(uint64_t(r.a1)*1000u,86400000u)):0u;
                }
                if(r.target==kLocalSmartTargetGameObjectGuid&&r.t1)smartWorldObjectRespawn(n.mapId,n.instanceId,r.t1,r.a1,players); // 4.1389 (P15 RespawnTarget.goRespawnTime: action_param1)
                break;
            case kLocalSmartActionSimpleTalk:{
                const uint64_t to=player(lastInvoker,players)?lastInvoker:0;
                for(const auto& t:targets)if(t.m)smartSpeak(t.m->guid,uint8_t(r.a1),to,players);
                break;}
            case kLocalSmartActionSetFaction:
                // SetFaction(id), or the template's faction back for 0.
                for(const auto& t:targets)if(t.m)t.m->npcFactionOverride=r.a1;
                break;
            // ---- 2.42 actions
            case kLocalSmartActionMorph:
                // SMART_ACTION_MORPH_TO_ENTRY_OR_MODEL: the chosen display of
                // another creature_template (a1), or a raw model id (a2);
                // both zero reads back the target's own template display
                // (Creature::DeMorph).
                for(const auto& t:targets) {
                    if(!t.m)continue;
                    if(r.a1){const auto* other=content->npc(r.a1);if(other&&other->displayId)t.m->displayId=other->displayId;}
                    else if(r.a2)t.m->displayId=r.a2;
                    else{const auto* own=content->npc(t.m->entry);if(own)t.m->displayId=own->displayId;}
                }
                break;
            case kLocalSmartActionSetReactState:for(const auto& t:targets)if(t.m)t.m->npcReactState=uint8_t(std::min<uint32_t>(r.a1,2));break;
            case kLocalSmartActionGoSetGoState:smartSetGoState(r.a1,targets,n.instanceId);break;
            // the objects of the creature's instance.
            case kLocalSmartActionActivateGameObject:smartActivateObjects(n.instanceId,r.a1!=0,targets);break;
            case kLocalSmartActionSetGoFlag:smartObjectFlags(n.instanceId,0,r.a1,targets);break;
            case kLocalSmartActionAddGoFlag:smartObjectFlags(n.instanceId,1,r.a1,targets);break;
            case kLocalSmartActionRemoveGoFlag:smartObjectFlags(n.instanceId,2,r.a1,targets);break;
            case kLocalSmartActionSetGoLootState:smartObjectLootState(n.instanceId,r.a1,targets);break;
            case kLocalSmartActionThreatSinglePct:for(const auto& t:targets)if(t.p)modifyThreatPct(n,t.p->guid,std::max<int32_t>(-100,int32_t(r.a1)-int32_t(r.a2)));break;
            case kLocalSmartActionThreatAllPct:for(const auto& e:n.threat)if(e.guid)modifyThreatPct(n,e.guid,std::max<int32_t>(-100,int32_t(r.a1)-int32_t(r.a2)));break;
            case kLocalSmartActionSetUnitFlag:case kLocalSmartActionRemoveUnitFlag:
                // type 0 = UNIT_FIELD_FLAGS; 4.1114 type 1 UNIT_FIELD_FLAGS_2, which no local rule reads (kept as state).
                for(const auto& t:targets)if(t.m) {
                    if(!r.a2)npcSetUnitFlags(*t.m,r.a1,r.action==kLocalSmartActionSetUnitFlag);
                    else if(r.a2==1)t.m->npcUnitFlags2=r.action==kLocalSmartActionSetUnitFlag?t.m->npcUnitFlags2|r.a1:t.m->npcUnitFlags2&~r.a1;
                }
                break;
            case kLocalSmartActionCombatStop:
                // Unit::CombatStop(true) with evade suppressed: the victim, the
                // threat list and the cast go; no EVADE / reset runs.
                npcCancelChannelOrCast(n);n.npcNextSwingSpellId=0;n.npcNextSwingTargetGuid=0;
                n.targetGuid=0;n.threat={};n.talkEngaged=false;n.smartCombatStopped=true;
                break;
            case kLocalSmartActionCallKilledMonster:smartKilledMonster(n,r,targets,lastInvoker,players);break;
            case kLocalSmartActionCallAreaExploredOrEventHappens:case kLocalSmartActionCallGroupEventHappens:smartQuestEvent(n,r,targets,players);break;
            case kLocalSmartActionUpdateTemplate:for(const auto& t:targets)if(t.m)npcUpdateTemplate(*t.m,r.a1,r.a2!=0);break;
            // Unit::SetPhaseMask(mask): the creature is seen by the characters sharing a bit with it
            // (WorldObject::InSamePhase; localPhaseVisible), until its respawn takes the spawn's mask again.
            // Player::ActivateTaxiPathTo(path): busy and money checks, the path's price.
            case kLocalSmartActionActivateTaxi:for(const auto& t:targets)if(t.p)spellSendTaxi(*t.p,r.a1,0);break;
            // SMART_ACTION_SET_ORIENTATION_TARGET: the creature targets face their home (0) or the source (2).
            case kLocalSmartActionResetGameObject:smartResetGameObjects(n.instanceId,targets);break; // 4.1161
            case kLocalSmartActionSetOrientationTarget:{
                // type 1: target.o; type 3: SetFacingToObject of each target the parameters select (GetTargets).
                std::vector<std::array<float,2>> faces;
                if(r.a1==3) {
                    auto pick=r;pick.target=r.a2;pick.t1=r.a3;pick.t2=r.a4;pick.t3=r.a5;pick.t4=r.a6;
                    for(const auto& f:smartTargets(n,pick,lastInvoker,players)) {
                        if(f.p)faces.push_back({f.p->x,f.p->y});else if(f.m)faces.push_back({f.m->x,f.m->y});
                    }
                }
                for(const auto& t:targets)if(t.m) {
                    if(r.a1==2){if(t.m!=&n)t.m->orientation=std::atan2(n.y-t.m->y,n.x-t.m->x);}
                    else if(r.a1==1)t.m->orientation=r.o;
                    else if(r.a1==3){for(const auto& f:faces)t.m->orientation=std::atan2(f[1]-t.m->y,f[0]-t.m->x);}
                    else t.m->orientation=t.m->spawnOrientation;
                }
                break;}
            // Unit::RemoveAllGameObjects: the objects each creature target owns (m_gameObj) leave.
            case kLocalSmartActionRemoveAllGameobjects:for(const auto& t:targets)if(t.m){const uint64_t g=t.m->guid;despawnObjects([&](const LocalTransientObject& o){return o.owner==g;},players);}break;
            case kLocalSmartActionSetIngamePhaseMask:
                for(const auto& t:targets) {
                    if(t.m){t.m->requiredPhaseMask=r.a1;t.m->excludedPhaseMask=0;}
                    // Unit::SetPhaseMask on a character: its view until its phase auras change.
                    else if(t.p&&r.a1){t.p->phaseMask=r.a1;smartPhaseOverrides[t.p->guid]=r.a1;LOG_INFO("[LOCAL_SMART] phase player=",t.p->guid," mask=",r.a1);}
                }
                break;
            case kLocalSmartActionDie:
                // KillSelf now, or after the delay (Unit::Kill(me, me)).
                if(r.a1){n.npcDiePending=true;n.npcDieDelayMs=r.a1;}
                else npcKillSelf(n,players);
                break;
            case kLocalSmartActionPlayerRide:
                // the invoker character casts the ride spell at the creature: Unit::_EnterVehicle (the scripted
                // boarding at the settle step).
                // a cross cast's character casters (a3/a4) alike.
                {
                    std::vector<LocalRealmPlayer*> riders;
                    if(!r.a3){if(auto* inv=player(lastInvoker,players))riders.push_back(inv);}
                    else{auto casterRow=r;casterRow.target=r.a3;casterRow.t1=r.a4;casterRow.t2=0;casterRow.t3=0;casterRow.t4=0;
                        for(const auto& c:smartTargets(n,casterRow,lastInvoker,players))if(c.p)riders.push_back(c.p);}
                    for(auto* rider:riders)if(rider&&!rider->dead&&rider->health&&!rider->vehicleGuid)
                        for(const auto& t:targets)if(t.m&&!t.m->dead&&t.m->vehicleId&&t.m->vehicleSeatCount&&pendingVehicleBoards.size()<64) {
                            pendingVehicleBoards.push_back({rider->guid,t.m->guid});
                            LOG_INFO("[LOCAL_VEHICLE] scripted ride player=",rider->guid," vehicle=",t.m->guid);
                            break;
                        }
                }
                break;
            case kLocalSmartActionPlayerScriptCast:{
                // P15 the characters of a3 (the invoker, stored list a4, the summoner) cast a1 at the creature - a spell whose
                // script a hand-written runtime carries (npc_spell_scripts.PLAYER_SCRIPT_CROSS_CASTS).
                std::vector<LocalRealmPlayer*> casters;
                if(r.a3==kLocalSmartTargetInvoker){if(auto* inv=player(lastInvoker,players))casters.push_back(inv);}
                else{auto casterRow=r;casterRow.target=r.a3;casterRow.t1=r.a4;casterRow.t2=0;casterRow.t3=0;casterRow.t4=0;
                    for(const auto& c:smartTargets(n,casterRow,lastInvoker,players))if(c.p)casters.push_back(c.p);}
                for(auto* c:casters)if(c&&!c->dead&&c->health&&r.a1==kLocalDrakeHuntSpell)
                    for(const auto& t:targets)if(t.m&&!t.m->dead)drakeHuntCast(*t.m,*c);
                break;}
            case kLocalSmartActionRideVehicle:
                // AuraEffect::HandleAuraControlVehicle: the creature's _EnterVehicle(target, seat) - the asked seat, or
                // the first free one (255); a seat another passenger holds, or a creature already seated, stays as it is.
            {
                // a3 set: the cross cast's creature casters (a3 their target type, a4..a6 its parameters) are the riders.
                std::vector<LocalRealmNpc*> riders;
                if(r.a3){auto casterRow=r;casterRow.target=r.a3;casterRow.t1=r.a4;casterRow.t2=r.a5;casterRow.t3=r.a6;casterRow.t4=0;
                    for(const auto& c:smartTargets(n,casterRow,lastInvoker,players))if(c.m)riders.push_back(c.m);}
                else riders.push_back(&n);
                for(auto* rider:riders)
                for(const auto& t:targets)if(t.m&&t.m!=rider&&!t.m->dead&&!rider->dead&&!vehicleRiderOf(rider->guid)) {
                    const LocalRideVehicleSeat* chosen=nullptr;
                    for(const auto& seat:kLocalRideVehicleSeats) {
                        if(seat.entry!=t.m->entry||(r.a1!=255&&seat.seat!=r.a1))continue;
                        const uint64_t hull=t.m->guid;
                        if(std::any_of(vehicleRiders.begin(),vehicleRiders.end(),[&](const VehicleRider& v){return v.vehicle==hull&&v.seat==seat.seat;}))continue;
                        chosen=&seat;break;
                    }
                    if(!chosen)continue;
                    vehicleRiders.push_back({t.m->guid,rider->guid,uint8_t(chosen->seat),false,chosen->x,chosen->y,chosen->z});
                    LOG_INFO("[LOCAL_VEHICLE] ride vehicle=",t.m->guid," rider=",rider->guid," seat=",chosen->seat);
                    break;
                }
            }
                break;
            case kLocalSmartActionExitVehicle:
                // Unit::ExitVehicle: the rider leaves its seat where it is.
                for(const auto& t:targets)if(t.m)std::erase_if(vehicleRiders,[&](const VehicleRider& v){return v.rider==t.m->guid;});
                // P14 a character passenger of the creature's own kit (the generator admits SMART_TARGET_VEHICLE_PASSENGER of every
                // seat alone, so all its characters are targets): the kit's character riders leave (settlePendingScriptKills).
                for(const auto& t:targets)if(t.p&&t.p->vehicleGuid&&pendingVehicleEjects.size()<64&&
                    std::find(pendingVehicleEjects.begin(),pendingVehicleEjects.end(),t.p->vehicleGuid)==pendingVehicleEjects.end())
                    pendingVehicleEjects.push_back(t.p->vehicleGuid);
                break;
            case kLocalSmartActionForceDespawn:
                // DespawnOrUnsummon(delay, forceRespawnTimer): at least one tick later.
                for(const auto& t:targets)if(t.m){t.m->npcDespawnPending=true;t.m->npcDespawnDelayMs=std::max<uint32_t>(1,r.a1);t.m->npcDespawnRespawnSeconds=r.a2;}
                // GameObject::DespawnOrUnsummon of a summoned object target (its timer cut to the delay).
                for(const auto& t:targets)if(t.transientGuid)for(auto& o:transientObjects)if(o.guid==t.transientGuid) {
                    o.timed=true;o.remainingMs=std::min<uint32_t>(o.remainingMs?o.remainingMs:UINT32_MAX,std::max<uint32_t>(1,r.a1));
                }
                // a placed open-world catalog object: it leaves the world after the delay until its (forced) respawn.
                for(const auto& t:targets)if(t.g&&!t.transientGuid&&t.g->catalogObject&&!t.g->instanceObject&&!n.instanceId)
                    despawnWorldObject(*t.g,r.a1,r.a2);
                // P14 R5 F8 an instance spawn (Brann's Protective Bubble guid 50363): despawnInstanceObject.
                for(const auto& t:targets)if(t.g&&!t.transientGuid&&t.g->instanceObject&&n.instanceId)despawnInstanceObject(n.instanceId,*t.g,r.a1,r.a2);
                break;
            case kLocalSmartActionGoSpellHit:{
                // the creature's cast whose spell_linked_spell cast (triggered, by the creature) is an ACTIVATE_OBJECT
                // at TARGET_GAMEOBJECT_NEARBY_ENTRY: Spell::SelectImplicitNearbyTargets takes the nearest object of the
                // entries whose phase has none of the excluded bits (the implicit-target conditions), within the spell's
                // range; EffectActivateObject's Open is GameObject::Use by the creature (no gossip for a creature user),
                // then SmartGameObjectAI::SpellHit of the linked spell (Mekgineer Thermaplugg's Activate Bomb at the
                // Gnome Faces). Not kept: Use's button state change and its auto-reset (the faces' own SpellHit row sets
                // the state), the linked spell's SEND_EVENT (nothing handles it at the pin).
                const LocalGoCreatureSpellHit* hit=nullptr;
                for(const auto& h:kLocalGoCreatureSpellHits){if(h.spell==0xffffffffu)break;if(h.spell==r.a1){hit=&h;break;}}
                // F4r3 ACTIVATE_OBJECT Despawn (GameObjectActions 15, activation 15): Spell::EffectActivateObject -> GameObject::DespawnOrUnsummon of
                // the nearest object of the entries within the spell's yards - the Toy Train Set 193963 an item placed (a transient wild
                // object) that Lil' XT 76092 / the Train Wrecker 62943 hit; its own SPELLHIT row despawns it as well. GERATEN: the transient
                // object despawns at once (timer 1 ms); the object's SmartGameObjectAI is not fired for it.
                if(hit&&hit->activation==15) {
                    LocalTransientObject* tb=nullptr;float td=0;
                    for(auto& o:transientObjects) {
                        if(o.mapId!=n.mapId||o.instanceId!=n.instanceId||!o.entry||std::find(std::begin(hit->entries),std::end(hit->entries),o.entry)==std::end(hit->entries))continue;
                        const float d=distance2(n.x,n.y,n.z,o.x,o.y,o.z);
                        if(d>float(hit->yards)*float(hit->yards))continue;
                        if(!tb||d<td){tb=&o;td=d;}
                    }
                    if(tb){tb->timed=true;tb->remainingMs=1;LOG_INFO("[LOCAL_NPC_SMART] go despawn spell npc=",n.guid," object=",tb->guid," spell=",hit->spell);}
                    break;
                }
                if(!hit||!content||!n.instanceId)break;
                const LocalGameObject* best=nullptr;float bestD=0;
                for(const auto* o:content->instanceObjectsNear(n.mapId,n.x,n.y,float(hit->yards))) {
                    if(!o||!o->instanceObject||!instanceObjectInMode(n.instanceId,*o))continue;
                    if(std::find(std::begin(hit->entries),std::end(hit->entries),o->entry)==std::end(hit->entries)||!o->entry)continue;
                    if(objectEffectivePhaseMask(n.instanceId,*o)&hit->notPhaseMask)continue;
                    const float d=distance2(n.x,n.y,n.z,o->x,o->y,o->z);
                    if(d>float(hit->yards)*float(hit->yards))continue;
                    if(!best||d<bestD){best=o;bestD=d;}
                }
                if(!best)break;
                if(auto* s=goSmartFor(n.instanceId,*best,players,true))goSmartFire(*s,*best,kLocalSmartEventSpellHit,n.guid,players,hit->spell);
                LOG_INFO("[LOCAL_NPC_SMART] go spell hit npc=",n.guid," object=",best->id," spell=",hit->spell);
                break;}
            case kLocalSmartActionSetInvincibilityHp:
                for(const auto& t:targets)if(t.m)t.m->npcInvincibleHp=r.a2?uint32_t(uint64_t(t.m->maxHealth)*std::min<uint32_t>(r.a2,100)/100):r.a1;
                break;
            case kLocalSmartActionSetData:
                for(const auto& t:targets) {
                    if(t.m&&!t.m->scriptActorId)smartSetData(*t.m,r.a1,r.a2,n.guid,players);
                    // P15 a summoned object's SmartGameObjectAI (the closest search's adapter names it by guid): Archbishop
                    // Landgren's SetData at his summoned corpse
                    else if(t.g&&t.transientGuid){if(const auto* placed=transientObject(t.transientGuid))if(auto* s=goSmartForTransient(*placed,players))
                        if(const auto o=goSmartObject(*s))goSmartSetData(*s,*o,r.a1,r.a2,n.guid,players);}
                    // SmartGameObjectAI::SetData of an instance object with its own script
                    // and of an open-world object with its own script (a Manaforge control console's technician)
                    else if(t.g&&(t.g->instanceObject?n.instanceId!=0:n.instanceId==0))if(auto* s=goSmartFor(n.instanceId,*t.g,players,true))goSmartSetData(*s,*t.g,r.a1,r.a2,n.guid,players);
                }
                break;
            case kLocalSmartActionIncData:
                // SMART_ACTION_INC_DATA: GetData(field) + increment through
                // SetData, on a SmartAI target only (a C++ AI is skipped).
                for(const auto& t:targets)if(t.m&&!t.m->scriptActorId&&!bindAI(*t.m,players))smartSetData(*t.m,r.a1,smartGetData(*t.m,r.a1)+r.a2,n.guid,players);
                break;
            case kLocalSmartActionKillUnit:
                for(const auto& t:targets){if(t.m)npcKillSelf(*t.m,players);else if(t.p)killPlayerByScript(*t.p,players);}
                break;
            case kLocalSmartActionSetCounter:
                // counterId, value, reset, subtract - on the creature targets,
                // or the script's own counters without a target.
                if(targets.empty())smartStoreCounter(n,r.a1,r.a2,r.a3!=0,r.a4!=0,players);
                else for(const auto& t:targets) {
                    if(t.m&&!t.m->scriptActorId)smartStoreCounter(*t.m,r.a1,r.a2,r.a3!=0,r.a4!=0,players);
                    // SmartGameObjectAI::GetScript()->StoreCounter of an object with its own script.
                    else if(t.g&&instanceObjectInScope(*t.g,n.instanceId))if(auto* s=goSmartFor(n.instanceId,*t.g,players,true))
                        goSmartStoreCounter(*s,*t.g,r.a1,r.a2,r.a3!=0,r.a4!=0,players);
                }
                break;
            case kLocalSmartActionStoreTargetList:{
                // F7 SmartScript::StoreTargetList keeps WorldObjects: a placed object (the closest gameobject target: the Azsharite /
                // Blight Crystal formations) is kept as kLocalStoredObjectBit | its catalog id, resolved again by the stored-target selector.
                // GERATEN: an object a creature summoned (transientGuid) keeps its own guid and is not resolved again (only catalog objects are).
                std::vector<uint64_t> guids;for(const auto& t:targets)guids.push_back(t.p||t.m||t.transientGuid||!t.g?t.guid():(kLocalStoredObjectBit|uint64_t(t.g->id)));
                auto it=std::find_if(n.smartStoredTargets.begin(),n.smartStoredTargets.end(),[&](const auto& stored){return stored.first==r.a1;});
                if(it!=n.smartStoredTargets.end())it->second=std::move(guids);
                else if(n.smartStoredTargets.size()<16)n.smartStoredTargets.push_back({r.a1,std::move(guids)});
                break;}
            case kLocalSmartActionCreateTimedEvent:{
                // id, min, max, repeatMin, repeatMax, chance: an UPDATE event whose
                // action fires TIMED_EVENT_TRIGGERED(id); NOT_REPEATABLE without a repeat.
                if(n.smartTimedEvents.size()>=16)break;
                LocalRealmNpc::SmartTimedEvent ev;ev.id=r.a1;ev.timerMs=smartRoll(r.a2,r.a3);ev.repeatMinMs=r.a4;ev.repeatMaxMs=r.a5;
                ev.chance=uint8_t(r.a6?std::min<uint32_t>(r.a6,100):100);ev.once=!r.a4&&!r.a5;
                n.smartTimedEvents.push_back(ev);
                break;}
            case kLocalSmartActionTriggerTimedEvent:
                smartFireEvents(n,kLocalSmartEventTimedEventTriggered,0,players,r.a1);
                // xinef: a NOT_REPEATABLE row removes the stored event of its id.
                if(r.once())std::erase_if(n.smartTimedEvents,[&](const auto& ev){return ev.id==r.a1;});
                break;
            case kLocalSmartActionRemoveTimedEvent:std::erase_if(n.smartTimedEvents,[&](const auto& ev){return ev.id==r.a1;});break;
            case kLocalSmartActionTriggerRandomTimedEvent:smartFireEvents(n,kLocalSmartEventTimedEventTriggered,0,players,smartRoll(r.a1,r.a2));break;
            case kLocalSmartActionAddAura:
                // Unit::AddAura(spell, target): the aura part alone, no cast
                // time, cost, range or hit roll; the creature stands as caster.
                // a spell without unit-owned aura effects creates nothing
                // (Aura::BuildEffectMaskForOwner): the generator carries it inert.
                if(smartPhaseAddAura(n,r.spellId(),targets))break; // 4.1462 a phase aura: local_phasing_extras.inc
                // Scourge Disguise Instability 51971 at a character (the generator's SCOURGE_DISGUISE_INSTABILITY): its ported script.
                if(r.spellId()==51971u){for(const auto& t:targets)if(t.p)localScourgeDisguiseInstability(*t.p);break;}
                if(localNpcInertCast(r.owner,r.row))break;
                if(const auto* d=npcResolveSpell(r.spellId());npcSpellUsable(d))for(const auto& t:targets) {
                    if(t.m&&npcAddAuraControl(n,*t.m,*d,players))continue; // 4.1435 an entry-area control aura on the creature
                    if(t.m)npcApplyPositive(n,*t.m,*d,players,true);
                    else if(t.p&&npcSpellHasAura(*d)&&!t.p->dead&&t.p->health)npcAuraApply(n,*t.p,*d,players,false,false);
                    // F8 a lone MOD_STUN at the caster (decoded as the creature's self stun, npcSelfControl 1: Exhaustion 35492): Unit::AddAura builds
                    // the aura on the character whatever the effect's target - its stun, as a hostile control aura lands (npcPlayerControl 1).
                    else if(t.p&&d->npcSelfControl==1&&!d->npcPlayerControl&&!t.p->dead&&t.p->health) {
                        LocalSpellDefinition asControl=*d;asControl.npcPlayerControl=1;asControl.npcPositive=false;
                        npcAuraApply(n,*t.p,asControl,players,false,false);
                    }
                }
                break;
            case kLocalSmartActionCallScriptReset:smartOnReset(n,players);break;
            case kLocalSmartActionSetRangedMovement:
                // MoveChase(victim, distance, angle) on the creature targets that
                // have a victim: the chase distance (the angle is not modelled).
                for(const auto& t:targets)if(t.m&&t.m->targetGuid&&t.m->npcCombatMove)smartSetRangeMode(*t.m,r.a1>0,float(r.a1));
                break;
            case kLocalSmartActionSetHealthRegen:for(const auto& t:targets)if(t.m)t.m->npcRegenDisabled=r.a1==0;break;
            case kLocalSmartActionSetPower:case kLocalSmartActionAddPower:case kLocalSmartActionRemovePower:
                for(const auto& t:targets)smartSetPower(t,r.a1,r.a2,r.action==kLocalSmartActionSetPower?0:r.action==kLocalSmartActionAddPower?1:2);
                break;
            case kLocalSmartActionSetCorpseDelay:for(const auto& t:targets)if(t.m)t.m->npcCorpseDelayOverride=r.a1;break;
            case kLocalSmartActionDisableEvade:n.npcEvadeDisabled=r.a1!=0;break;
            case kLocalSmartActionSetSightDist:for(const auto& t:targets)if(t.m)t.m->npcSightDistance=r.a1;break;
            case kLocalSmartActionAddThreat:
                // ThreatMgr::AddThreat(target, threatINC - threatDEC) in whole points.
                for(const auto& t:targets)if(t.p&&npcCanAttack(*t.p,n)) {
                    const int64_t delta=(int64_t(r.a1)-int64_t(r.a2))*1000;
                    if(delta>=0)addThreat(n,t.p->guid,uint64_t(delta));
                    else for(auto& e:n.threat)if(e.guid==t.p->guid)e.amount=uint64_t(std::max<int64_t>(0,int64_t(e.amount)+delta));
                    if(!n.targetGuid)selectThreatTarget(n,players);
                }
                // P14 a creature target it may fight (ThreatMgr::AddThreat on the unit): its threat entry, as a creature foe's.
                for(const auto& t:targets)if(t.m&&t.m!=&n&&!t.m->dead&&npcsCanFight(n,*t.m)) {
                    const int64_t delta=(int64_t(r.a1)-int64_t(r.a2))*1000;
                    if(delta>=0)addThreat(n,t.m->guid,uint64_t(delta));
                    else for(auto& e:n.threat)if(e.guid==t.m->guid)e.amount=uint64_t(std::max<int64_t>(0,int64_t(e.amount)+delta));
                }
                break;
            case kLocalSmartActionSetHealthPct:
                for(const auto& t:targets) {
                    if(t.m&&!t.m->dead)t.m->health=std::clamp<uint32_t>(uint32_t(uint64_t(t.m->maxHealth)*std::min<uint32_t>(r.a1,100)/100),1u,t.m->maxHealth);
                    else if(t.p&&!t.p->dead)t.p->health=std::clamp<uint32_t>(uint32_t(uint64_t(t.p->maxHealth)*std::min<uint32_t>(r.a1,100)/100),1u,t.p->maxHealth);
                }
                break;
            case kLocalSmartActionSetCombatDistance:for(const auto& t:targets)if(t.m)t.m->npcCombatDistance=r.a1;break;
            case kLocalSmartActionAddImmunity:case kLocalSmartActionRemoveImmunity:
                // ApplySpellImmune(id, type, value, apply): type 2 school, 3
                // damage (school masks), 5 mechanic, 6 spell id.
                for(const auto& t:targets)if(t.m)npcApplyImmunity(*t.m,r.a2,r.a3,r.action==kLocalSmartActionAddImmunity);
                break;
            case kLocalSmartActionSetEventFlagReset:n.smartPhaseResetDisabled=r.a1==0;break;
            case kLocalSmartActionAttackStop:
                // Unit::AttackStop on the targets: a creature drops its victim
                // (the threat list re-selects one), a character its auto-attack.
                for(const auto& t:targets){if(t.m){t.m->targetGuid=0;t.m->npcNextSwingSpellId=0;}else if(t.p){t.p->attackTarget=0;localStopRangedAuto(*t.p);}}
                break;
            case kLocalSmartActionFlee:
                // SMART_ACTION_FLEE_FOR_ASSIST: Creature::DoFleeToGetAssistance
                // with the emote - the tick runs the creature-talk companion's
                // flee (an assistant within 30 yd in line of sight, else a timed
                // flight) for this request.
                n.smartFleeRequested=true;n.smartFleeEmote=r.a1!=0;
                break;
            case kLocalSmartActionFleeTimed:
                // SMART_ACTION_FLEE: MoveFleeing(me, fleeTime) - the tick runs the timed flight.
                n.smartFleeTimedMs=r.a1;
                break;
            // ---- 2.38 actions
            case kLocalSmartActionSummonCreature:{
                // creature, TempSummonType, duration, attackInvoker (2: the
                // invoker itself, 1: the target), attackScriptOwner (creature
                // against creature: not modelled): at each target's position
                // plus the row offset, at random points, or at the row position.
                const auto attack=[&](LocalRealmNpc* s,LocalRealmPlayer* t){
                    if(!s)return;
                    LocalRealmPlayer* victim=r.a4==2?player(lastInvoker,players):r.a4?t:nullptr;
                    if(victim&&!victim->dead&&npcCanAttack(*victim,*s)){addThreat(*s,victim->guid,1);s->targetGuid=victim->guid;}
                };
                if(r.target==kLocalSmartTargetRandomPoint) {
                    for(uint32_t i=0;i<r.t2&&i<10;++i) {
                        float x,y,z;
                        if(r.t3)npcRandomPoint(n.mapId,n.x,n.y,n.z,float(r.t1),x,y,z);else npcRandomPoint(n.mapId,r.x,r.y,r.z,float(r.t1),x,y,z); // 4.1869 GetRandomPoint's ground
                        attack(npcSummon(n,r.a1,x,y,z,n.orientation,uint8_t(r.a2),r.a3,0,false,players),player(lastInvoker,players));
                    }
                    break;
                }
                for(const auto& t:targets) {
                    float x=t.p?t.p->x:t.m->x,y=t.p?t.p->y:t.m->y,z=t.p?t.p->z:t.m->z,o=t.p?t.p->orientation:t.m->orientation;
                    attack(npcSummon(n,r.a1,x+r.x,y+r.y,z+r.z,o+r.o,uint8_t(r.a2),r.a3,0,false,players),r.a4==2?player(lastInvoker,players):t.p);
                }
                if(r.target==kLocalSmartTargetPosition)attack(npcSummon(n,r.a1,r.x,r.y,r.z,r.o,uint8_t(r.a2),r.a3,0,false,players),player(lastInvoker,players));
                break;}
            case kLocalSmartActionFollow:
                // SmartAI::SetFollow on the first unit target; none / self stops.
                if(r.target==kLocalSmartTargetNone||r.target==kLocalSmartTargetSelf){smartStopFollow(n,false,players);break;}
                for(const auto& t:targets)if(t.guid()!=n.guid) {
                    const float angle=r.a2>6?float(r.a2)*3.14159265f/180.f:float(r.a2);
                    smartSetFollow(n,t.guid(),float(r.a1)+0.1f,angle,r.a4,r.a3,uint8_t(r.a5),r.a6!=0);
                    break;
                }
                break;
            case kLocalSmartActionFollowGroup:{
                // P14 SMART_ACTION_FOLLOW_GROUP (SmartScript::ProcessAction): followState 0 clears the creature targets'
                // movement (MotionMaster::Clear: the follow ends, the default generator resumes); else each creature target,
                // the itr-th one, MoveFollow(me, dist / 100 (integer yards), the type's angle) with membCount = targets.size().
                if(!r.a1){for(const auto& t:targets)if(t.m&&t.m!=&n){smartStopFollow(*t.m,false,players);npcMoveIdle(*t.m);}break;}
                const float pi=3.14159265f,dist=float(r.a3/100),members=float(uint8_t(targets.size()));uint32_t itr=1;
                for(const auto& t:targets)if(t.m&&t.m!=&n) {
                    const float k=float(itr-1),line=dist*float((itr-1)/2+1);float d=dist,angle=0;
                    switch(r.a2) {
                        case 1:angle=(members>4?pi*2/members:pi/2)*float(itr);break;      // FOLLOW_TYPE_CIRCLE
                        case 2:angle=pi/2+pi/members*k;break;                              // SEMI_CIRCLE_BEHIND
                        case 3:angle=pi+pi/2+pi/members*k;break;                           // SEMI_CIRCLE_FRONT
                        case 4:d=line;angle=itr%2?0.f:pi;break;                            // LINE
                        case 5:d=line;angle=itr%2?pi/2:pi*1.5f;break;                      // COLUMN
                        case 6:d=line;angle=itr%2?pi-pi/4:pi+pi/4;break;                   // ANGULAR
                        default:continue;
                    }
                    smartSetFollow(*t.m,n.guid,d,angle,0,0,0,false);++itr;
                }
                break;}
            case kLocalSmartActionSetInCombatWithZone:
                if(!targets.empty())smartSetInCombatWithZone(n,float(r.t2),players);
                break;
            case kLocalSmartActionMoveForward:{
                // GetClosePoint at the distance in the facing direction.
                const float x=n.x+float(r.a1)*std::cos(n.orientation),y=n.y+float(r.a1)*std::sin(n.orientation);
                npcMovePoint(n,kLocalSmartRandomPoint,x,y,n.z);
                break;}
            case kLocalSmartActionSetVisibility:
                for(const auto& t:targets)if(t.m)t.m->npcHidden=r.a1==0;
                break;
            case kLocalSmartActionEscortStart:{
                // run/walk, pathId, canRepeat, quest, despawnTime, reactState;
                // player targets become the escort's own targets.
                bool anyPlayer=false;for(const auto& t:targets)if(t.p)anyPlayer=true;
                if(anyPlayer) {
                    std::vector<uint64_t> guids;for(const auto& t:targets)guids.push_back(t.guid());
                    auto it=std::find_if(n.smartStoredTargets.begin(),n.smartStoredTargets.end(),[&](const auto& stored){return stored.first==kLocalSmartEscortTargets;});
                    if(it!=n.smartStoredTargets.end())it->second=std::move(guids);
                    else if(n.smartStoredTargets.size()<16)n.smartStoredTargets.push_back({kLocalSmartEscortTargets,std::move(guids)});
                }
                n.npcReactState=uint8_t(std::min<uint32_t>(r.a6,2));
                smartEscortStart(n,uint8_t(r.a1==3?2:r.a1),r.a2,r.a3!=0,lastInvoker,players);
                n.escortQuestId=r.a4;smartSetDespawnTime(n,r.a5);
                break;}
            case kLocalSmartActionEscortPause:
                // Not forced from an ESCORT_REACHED row (the creature stands at the point).
                smartEscortPause(n,r.a1,r.event!=kLocalSmartEventEscortReached,players);
                break;
            case kLocalSmartActionEscortStop:smartEscortStop(n,r.a1,r.a2,r.a3!=0,players);break;
            case kLocalSmartActionEscortResume:n.escortPauseMs=0;break;
            case kLocalSmartActionMoveToPos:{
                // pointId, transport, controlled, contactDistance, combatReach,
                // disableForceDestination: the row position, a random point, or
                // a random unit target's spot plus the row offset.
                if(r.target==kLocalSmartTargetPosition){npcMovePoint(n,r.a1,r.x,r.y,r.z);break;}
                if(r.target==kLocalSmartTargetRandomPoint){float x,y,z;npcRandomPoint(n.mapId,r.x,r.y,r.z,float(r.t1),x,y,z);npcMovePoint(n,r.a1,x,y,z);break;}
                if(targets.empty())break;
                const auto& t=targets[meleeRoll(uint32_t(targets.size()-1))];
                // 2.66: the target may be the closest gameobject (no combat reach).
                float x=t.p?t.p->x:t.m?t.m->x:t.g->x,y=t.p?t.p->y:t.m?t.m->y:t.g->y,z=t.p?t.p->z:t.m?t.m->z:t.g->z;
                const float contact=r.a5?(t.p?kLocalDefaultCombatReach:t.m?localCreatureCombatReach(content->npc(t.m->entry)):0.f)+float(r.a4):float(r.a4);
                if(contact>0) {
                    // GetNearPoint(me, contact, target->GetAngle(me)): the spot at
                    // the contact distance on the target's side facing the creature.
                    const float dx=n.x-x,dy=n.y-y,len=std::sqrt(dx*dx+dy*dy);
                    if(len>0.001f){x+=dx/len*contact;y+=dy/len*contact;}
                }
                npcMovePoint(n,r.a1,x+r.x,y+r.y,z+r.z);
                break;}
            // ---- 2.39
            case kLocalSmartActionWaypointStart:
                // pathId, repeat: LoadPath + MoveWaypoint on the creature targets.
                if(r.a1)for(const auto& t:targets)if(t.m)npcPatrolStart(*t.m,r.a1,r.a2!=0,0);
                break;
            case kLocalSmartActionStartClosestWaypoint:{
                // P14 SMART_ACTION_START_CLOSEST_WAYPOINT (pathId1, pathId2, repeat, forcedMovement, pathSource): the path of the
                // range whose first node lies closest (GetExactDistSq) - the running closest carried over the targets as the
                // reference keeps it - then SmartAI::StartPath(forcedMovement, path, repeat) on that creature target (the
                // generator admits FORCED_MOVEMENT_NONE waypoint_data ranges, carried in the escort table).
                float closest=std::numeric_limits<float>::max();uint32_t closestPath=0;
                for(const auto& t:targets)if(t.m) {
                    for(uint32_t path=r.a1;path&&path<=r.a2;++path) {
                        const auto range=localNpcWaypointPath(path);
                        if(range.first==range.second)continue;
                        const float d=distance2(t.m->x,t.m->y,t.m->z,range.first->x,range.first->y,range.first->z);
                        if(d<closest){closest=d;closestPath=path;}
                    }
                    if(closestPath)smartEscortStart(*t.m,0,closestPath,r.a3!=0,0,players);
                }
                break;}
            case kLocalSmartActionWaypointDataRandom:
                // pathId1, pathId2, repeat: a random path of the range.
                if(r.a1&&r.a2>=r.a1)for(const auto& t:targets)if(t.m)npcPatrolStart(*t.m,r.a1+meleeRoll(r.a2-r.a1),r.a3!=0,0);
                break;
            case kLocalSmartActionMovementStop:
                for(const auto& t:targets)if(t.m)npcStopMoving(*t.m);
                if(targets.empty())npcStopMoving(n);
                break;
            case kLocalSmartActionMovementPause:
                for(const auto& t:targets)if(t.m)npcMovementPause(*t.m,r.a1);
                if(targets.empty())npcMovementPause(n,r.a1);
                break;
            case kLocalSmartActionMovementResume:
                for(const auto& t:targets)if(t.m)npcMovementResume(*t.m,r.a1);
                if(targets.empty())npcMovementResume(n,r.a1);
                break;
            case kLocalSmartActionDoAction:{
                // actionId (negated with isNegative): SmartAI::DoAction on the
                // creature targets -> their ACTION_DONE rows.
                // 4.1464 (actionId, isNegative, instanceTarget) as SmartScriptMgr.h's doAction.
                const uint32_t actionId=r.a2?uint32_t(-int32_t(r.a1)):r.a1;
                // instanceTarget: InstanceScript::DoAction (the generator admits it on an instance port's map alone).
                if(r.a3){if(n.instanceId)instancePortDoAction(n.mapId,n.instanceId,int32_t(actionId));break;}
                // 3.04: a ported C++ script's own DoAction.
                for(const auto& t:targets)if(t.m&&!t.m->dead) {
                    if(auto* ai=bindAI(*t.m,players))ai->doAction(int32_t(actionId));
                    else smartFireEvents(*t.m,kLocalSmartEventActionDone,0,players,actionId,0,depth+1);
                }
                break;}
            case kLocalSmartActionSetGuid:{
                // invokerGUID, index: SmartScript::ProcessAction sends the row owner's guid (the last invoker's with
                // invokerGUID) to each creature target's AI (CreatureAI::SetGUID); a SmartAI's own SetGUID does nothing.
                const uint64_t sent=r.a1?lastInvoker:n.guid;
                if(sent)for(const auto& t:targets)if(t.m&&!t.m->dead)if(auto* ai=bindAI(*t.m,players))ai->setGuid(sent,int32_t(r.a2));
                break;}
            case kLocalSmartActionSetInstData:case kLocalSmartActionSetInstData64:
                // type 1: InstanceScript::SetBossState(field, data) with
                // its doors; type 0: InstanceScript::SetData(field, data).
                if(r.action==kLocalSmartActionSetInstData&&r.a3==1){if(n.instanceId)setBossState(n.instanceId,r.a1,uint8_t(std::min<uint32_t>(r.a2,255)));break;}
                smartSetInstanceData(n,r.a1,r.a2);
                break;
            // ---- 2.40 gossip and quest actions
            case kLocalSmartActionCloseGossip:
                // PlayerTalkClass->SendCloseGossip at every player target.
                for(const auto& t:targets)if(t.p)gossipClose(*t.p);
                break;
            case kLocalSmartActionSendGossipMenu:
                // (menuId, npcTextId): the menu prepared with the quests, or
                // the menus cleared, then the text shown from this creature.
                for(const auto& t:targets)if(t.p)gossipSendMenu(*t.p,n,r.a1,r.a2);
                break;
            case kLocalSmartActionSetGossipMenu:
                for(const auto& t:targets)if(t.m){t.m->npcGossipMenuOverridden=true;t.m->npcGossipMenuOverride=r.a1;}
                break;
            case kLocalSmartActionOfferQuest:
                for(const auto& t:targets)if(t.p)gossipOfferQuest(*t.p,n,r.a1,r.a2!=0);
                break;
            case kLocalSmartActionFailQuest:
                for(const auto& t:targets)if(t.p)gossipFailQuest(*t.p,r.a1);
                break;
            case kLocalSmartActionAddItem:
                // Player::AddItem(entry, count): the catalog's item into the
                // player's bags (a full bag keeps it, as StoreNewItem refuses).
                for(const auto& t:targets)if(t.p&&!t.p->dead&&content) {
                    if(addItem(*t.p,*content,r.a1,std::max<uint32_t>(1,r.a2))){questStatus(*t.p,*content);LOG_INFO("[LOCAL_SMART] add item player=",t.p->guid," item=",r.a1," count=",std::max<uint32_t>(1,r.a2));}
                }
                break;
            case kLocalSmartActionRemoveItem:
                // Player::DestroyItemCount(entry, count): from the bags.
                for(const auto& t:targets)if(t.p&&content){removeItem(*t.p,r.a1,std::max<uint32_t>(1,r.a2));questStatus(*t.p,*content);}
                break;
            case kLocalSmartActionSetNpcFlag:case kLocalSmartActionAddNpcFlag:case kLocalSmartActionRemoveNpcFlag:
                for(const auto& t:targets)if(t.m) {
                    const uint32_t current=npcEffectiveFlags(*t.m);
                    const uint32_t next=r.action==kLocalSmartActionSetNpcFlag?r.a1:r.action==kLocalSmartActionAddNpcFlag?(current|r.a1):(current&~r.a1);
                    npcSetFlags(*t.m,next);
                }
                break;
            case kLocalSmartActionCrossCast:{
                // spell, castFlags, the casters (a creature selector) cast at the
                // row's targets (SMARTCAST_AURA_NOT_PRESENT skips carriers).
                const auto* d=npcResolveSpell(r.a1);
                if(targets.empty()||!npcSpellUsable(d))break;
                auto casterRow=r;casterRow.target=r.a3;casterRow.t1=r.a4;casterRow.t2=r.a5;casterRow.t3=r.a6;casterRow.t4=0;
                auto castRow=r;castRow.action=kLocalSmartActionCast;castRow.a2=r.a2;castRow.a4=0;
                for(const auto& c:smartTargets(n,casterRow,lastInvoker,players)) {
                    if(!c.m||c.m->dead)continue;
                    for(const auto& t:targets) {
                        const int result=smartCastAt(*c.m,castRow,*d,t,players,silenced,stunned);
                        if(result==0&&c.m->npcCastingSpellId&&!(r.a2&kLocalSmartCastTriggered))break;
                    }
                }
                break;}
            case kLocalSmartActionSendTargetToTarget:{
                // id: the creature's stored list copied to the creature targets' scripts.
                const auto stored=std::find_if(n.smartStoredTargets.begin(),n.smartStoredTargets.end(),[&](const auto& e){return e.first==r.a1;});
                if(stored==n.smartStoredTargets.end())break;
                const auto guids=stored->second;
                for(const auto& t:targets)if(t.m) {
                    auto it=std::find_if(t.m->smartStoredTargets.begin(),t.m->smartStoredTargets.end(),[&](const auto& e){return e.first==r.a1;});
                    if(it!=t.m->smartStoredTargets.end())it->second=guids;
                    else if(t.m->smartStoredTargets.size()<16)t.m->smartStoredTargets.push_back({r.a1,guids});
                }
                break;}
            case kLocalSmartActionSetMovementSpeed:{
                // movementType (0 walk, 1 run), speedInteger, speedFraction: Unit::SetSpeed's rate.
                float fraction=float(r.a3);while(fraction>=1.f)fraction/=10.f;
                const float rate=std::clamp(float(r.a2)+fraction,0.f,50.f);
                for(const auto& t:targets)if(t.m){if(r.a1)t.m->npcRunSpeedRate=rate;else t.m->npcWalkSpeedRate=rate;}
                break;}
            case kLocalSmartActionStopMotion:
                // stopMoving, movementExpired (the active generator ends).
                for(const auto& t:targets)if(t.m){if(r.a1)npcStopMoving(*t.m);if(r.a2&&(t.m->npcMotion==1||t.m->npcMotion==5||t.m->npcMotion==3))npcMoveIdle(*t.m);}
                if(targets.empty()){if(r.a1)npcStopMoving(n);if(r.a2&&(n.npcMotion==1||n.npcMotion==5||n.npcMotion==3))npcMoveIdle(n);}
                break;
            case kLocalSmartActionMoveToPosTarget:
                // pointId: the creature targets walk to the row position.
                for(const auto& t:targets)if(t.m)npcMovePoint(*t.m,r.a1,r.x,r.y,r.z);
                break;
            case kLocalSmartActionRandomMove:{
                // MoveRandom(distance) on the creature targets, or the creature
                // itself without one; 0 stops (MoveIdle).
                // MoveRandom: a RandomMovementGenerator(distance) initialised
                // where the creature stands (not a spawned creature's delay).
                const auto moveRandom=[&](LocalRealmNpc& m){
                    if(!r.a1){npcMoveIdle(m);return;}
                    m.npcMotion=3;m.npcRandomDistance=r.a1;npcRandomInitialize(m,float(r.a1));m.npcRandomNextMoveMs=0;};
                bool found=false;
                for(const auto& t:targets)if(t.m){found=true;moveRandom(*t.m);}
                if(!found&&!n.dead)moveRandom(n);
                break;}
            case kLocalSmartActionJumpToPos:{
                // speedXY, speedZ, selfJump: the creature jumps to the row point,
                // a random point, or a random target's spot plus the offset.
                if(r.target==kLocalSmartTargetRandomPoint){float x,y,z;npcRandomPoint(n.mapId,r.x,r.y,r.z,float(r.t1),x,y,z);npcMoveJump(n,x,y,z,float(r.a1));break;}
                if(r.target==kLocalSmartTargetPosition){npcMoveJump(n,r.x,r.y,r.z,float(r.a1));break;}
                if(targets.empty())break;
                if(r.a3) {
                    // P14 or an object target (a closest gameobject: SelectRandomContainerElement takes any WorldObject).
                    const auto& t=targets[meleeRoll(uint32_t(targets.size()-1))];
                    const float tx=t.p?t.p->x:t.m?t.m->x:t.g?t.g->x:n.x,ty=t.p?t.p->y:t.m?t.m->y:t.g?t.g->y:n.y,tz=t.p?t.p->z:t.m?t.m->z:t.g?t.g->z:n.z;
                    if(t.p||t.m||t.g)npcMoveJump(n,tx+r.x,ty+r.y,tz+r.z,float(r.a1));
                } else for(const auto& t:targets)if(t.m)npcMoveJump(*t.m,r.x,r.y,r.z,float(r.a1));
                break;}
            case kLocalSmartActionSetHomePos:
                // The creature targets' spawn (a1) or current position; the row
                // position for the creature itself.
                for(const auto& t:targets)if(t.m) {
                    if(r.a1){t.m->homeX=t.m->spawnX;t.m->homeY=t.m->spawnY;t.m->homeZ=t.m->spawnZ;}
                    else {t.m->homeX=t.m->x;t.m->homeY=t.m->y;t.m->homeZ=t.m->z;}
                }
                if(targets.empty()&&r.target==kLocalSmartTargetPosition) {
                    if(r.a1){n.homeX=n.spawnX;n.homeY=n.spawnY;n.homeZ=n.spawnZ;}
                    else {n.homeX=r.x;n.homeY=r.y;n.homeZ=r.z;n.orientation=r.o;}
                }
                break;
            case kLocalSmartActionSetRoot:for(const auto& t:targets)if(t.m)t.m->npcRooted=r.a1!=0;break;
            case kLocalSmartActionSetRun:
                // SetWalk(!run) on the creature (targets or itself).
                if(targets.empty())n.npcWalking=r.a1==0;
                for(const auto& t:targets)if(t.m)t.m->npcWalking=r.a1==0;
                break;
            case kLocalSmartActionSetOrientation:{
                // random facing; a turn by the angle; the home facing (self), the
                // row facing (position), or facing the first target.
                if(r.a2){n.orientation=float(meleeRoll(6283))/1000.f;break;}
                if(r.a3){n.orientation=n.orientation+float(r.a3)*3.14159265f/180.f;break;}
                if(r.target==kLocalSmartTargetSelf)n.orientation=n.spawnOrientation;
                else if(r.target==kLocalSmartTargetPosition)n.orientation=r.o;
                // 2.64: the first target may be the closest gameobject (SetFacingToObject).
                else if(!targets.empty()){const auto& t=targets.front();const float tx=t.p?t.p->x:t.m?t.m->x:t.g->x,ty=t.p?t.p->y:t.m?t.m->y:t.g->y;n.orientation=std::atan2(ty-n.y,tx-n.x);}
                break;}
            case kLocalSmartActionCallRandomTimedList:case kLocalSmartActionCallRandomRangeTimedList:{
                // A random list of the ids (or of the range) on the creature
                // (SetScript9 keeps a running list unless allowOverride - here
                // the random calls override, as their action has no flag).
                // P14 SetScript9 reads the union: timedActionList.timerType is the second id (or the range's end) and
                // allowOverride the third id - a call with two or more ids runs the list as SMART_EVENT_UPDATE (in and
                // out of combat), one with three or more replaces a running list.
                const bool onSelf=r.target==kLocalSmartTargetSelf||r.target==kLocalSmartTargetNone;
                const uint8_t timerType=uint8_t(std::min<uint32_t>(r.a2,2));const bool allowOverride=r.a3!=0;
                if(fromList&&onSelf)break;
                uint32_t id=0;
                if(r.action==kLocalSmartActionCallRandomTimedList) {
                    uint32_t ids[6]={r.a1,r.a2,r.a3,r.a4,r.a5,r.a6};std::vector<uint32_t> valid;
                    for(auto v:ids)if(v)valid.push_back(v);
                    if(valid.empty())break;
                    id=valid[meleeRoll(uint32_t(valid.size()-1))];
                } else id=smartRoll(r.a1,r.a2);
                const auto list=localNpcSmartList(id);
                if(!onSelf) {
                    // P14 SetScript9 of the one picked id on each SmartAI creature target (the generator admits only target
                    // entries that run SmartAI); a target running a list keeps it, as on the creature itself.
                    for(const auto& t:targets)if(t.m&&!t.m->dead&&t.m!=&n&&(!t.m->smartListId||allowOverride)) {
                        auto& m=*t.m;
                        if(list.first==list.second){m.smartListId=0;m.smartListIndex=0;continue;}
                        if(!m.npcSpellTimerInitialized&&smartRowsUsable(m))smartEnsureInit(m,players);
                        m.smartListId=id;m.smartListIndex=0;m.smartListTimerType=timerType;
                        m.smartListTimer=smartRoll(list.first->p1,list.first->p2);m.smartInvoker=lastInvoker;
                    }
                    break;
                }
                if(n.smartListId&&!allowOverride)break;
                if(list.first==list.second){n.smartListId=0;n.smartListIndex=0;break;}
                n.smartListId=id;n.smartListIndex=0;n.smartListTimerType=timerType;
                n.smartListTimer=smartRoll(list.first->p1,list.first->p2);
                break;}
            // Cosmetic rows the runtime carries without a visible effect here
            // (sounds, emotes, sheath, run/walk, orientation, bytes, dynamic
            // flags, scale, spell visuals; REMOVE_AURAS_BY_TYPE has no handler
            // at the pin).
            // SMART_ACTION_SOUND / RANDOM_SOUND: WorldObject::PlayDirectSound at each
            // unit target (SMSG_PLAY_SOUND to the players in range, or the target player alone).
            // P20 LAN272 SMART_ACTION_PLAY_SPELL_VISUAL: each unit target's Unit::SendPlaySpellVisual(visualId) to its set, itself
            // too (visualIdImpact is not used by SmartScript); SMART_ACTION_PLAYMOVIE: each character target's
            // Player::SendMovieStart(entry).
            case kLocalSmartActionPlaySpellVisual:
                if(r.a1)for(const auto& t:targets) {
                    if(t.p)setNotice(kLocalNoticeSpellVisual,t.p->guid,0,r.a1,*t.p);
                    else if(t.m)setNotice(kLocalNoticeSpellVisual,t.m->guid,0,r.a1,*t.m);
                }
                break;
            case kLocalSmartActionPlayMovie:
                if(r.a1)for(const auto& t:targets)if(t.p)addressedNotice(kLocalNoticeTriggerMovie,*t.p,0,r.a1,0);
                break;
            case kLocalSmartActionSound:case kLocalSmartActionRandomSound:{
                uint32_t sound=r.a1;bool onlySelf=r.a2!=0;
                if(r.action==kLocalSmartActionRandomSound) {
                    std::array<uint32_t,4> sounds{};size_t count=0;
                    for(const auto id:{r.a1,r.a2,r.a3,r.a4})if(id)sounds[count++]=id;
                    sound=count?sounds[smartRoll(0,uint32_t(count-1))]:0;onlySelf=r.a5!=0;
                }
                if(!sound)break;
                for(const auto& t:targets) {
                    if(t.p)npcPlayDirectSound(n.guid,t.p->mapId,t.p->instanceId,t.p->x,t.p->y,t.p->z,sound,onlySelf?t.p:nullptr,players);
                    else if(t.m)npcPlayDirectSound(t.m->guid,t.m->mapId,t.m->instanceId,t.m->x,t.m->y,t.m->z,sound,nullptr,players);
                }
                break;}
            // SMART_ACTION_PLAY_EMOTE / RANDOM_EMOTE: Unit::HandleEmoteCommand on each creature target.
            case kLocalSmartActionPlayEmote:case kLocalSmartActionRandomEmote:{
                uint32_t emote=r.a1;
                if(r.action==kLocalSmartActionRandomEmote) {
                    std::array<uint32_t,6> emotes{};size_t count=0;
                    for(const auto id:{r.a1,r.a2,r.a3,r.a4,r.a5,r.a6})if(id)emotes[count++]=id;
                    emote=count?emotes[smartRoll(0,uint32_t(count-1))]:0;
                }
                if(emote)for(const auto& t:targets)if(t.m)npcHandleEmote(*t.m,emote,players);
                break;}
            // SMART_ACTION_SET_EMOTE_STATE: UNIT_NPC_EMOTESTATE on each creature target.
            case kLocalSmartActionSetEmoteState:
                for(const auto& t:targets)if(t.m){t.m->npcEmoteState=r.a1;t.m->npcEmoteStateSet=true;}
                break;
            // SMART_ACTION_MOUNT_TO_ENTRY_OR_MODEL: Mount(the creature's display, or the model); neither: Dismount.
            case kLocalSmartActionMount:
                for(const auto& t:targets)if(t.m) {
                    uint32_t display=0;
                    if(r.a1){if(const auto* d=content->npc(r.a1))display=d->displayId;else continue;}
                    else display=r.a2;
                    t.m->npcMountOverride=display;t.m->npcMountSet=true;
                }
                break;
            case kLocalSmartActionDismount:for(const auto& t:targets)if(t.m){t.m->npcMountOverride=0;t.m->npcMountSet=true;}break;
            // SMART_ACTION_EQUIP: an equipment id's items (GetEquipmentInfo) or the row's three, per the slot mask.
            case kLocalSmartActionEquip:
                for(const auto& t:targets)if(t.m) {
                    std::array<uint32_t,3> slot{r.a3,r.a4,r.a5};
                    if(const uint32_t id=uint32_t(int8_t(r.a1&0xffu));r.a1)if(!localCreatureEquipmentById(t.m->entry,id,slot))continue;
                    auto items=t.m->npcEquipSet?t.m->npcEquipOverride:localCreatureEquipment(t.m->spawnId,t.m->entry);
                    for(unsigned i=0;i<3;++i)if(!r.a2||(r.a2&(1u<<i)))items[i]=slot[i];
                    t.m->npcEquipOverride=items;t.m->npcEquipSet=true;
                }
                break;
            // SMART_ACTION_LOAD_EQUIPMENT: Creature::LoadEquipment(id, force).
            case kLocalSmartActionLoadEquipment:
                for(const auto& t:targets)if(t.m) {
                    if(!r.a1){if(r.a2){t.m->npcEquipOverride={};t.m->npcEquipSet=true;}continue;}
                    std::array<uint32_t,3> items{};
                    if(localCreatureEquipmentById(t.m->entry,r.a1,items)){t.m->npcEquipOverride=items;t.m->npcEquipSet=true;}
                }
                break;
            // SMART_ACTION_SET_SCALE: SetObjectScale(scale / 100).
            case kLocalSmartActionSetScale:
                for(const auto& t:targets)if(t.m&&r.a1&&r.a1<=10000)t.m->npcScale=float(r.a1)/100.f;
                break;
            // SMART_ACTION_SET/REMOVE_UNIT_FIELD_BYTES_1: SetByteFlag / RemoveByteFlag(UNIT_FIELD_BYTES_1, type, value).
            case kLocalSmartActionSetUnitBytes1:case kLocalSmartActionRemoveUnitBytes1:
                for(const auto& t:targets)if(t.m&&r.a2<4) {
                    const uint32_t bits=(r.a1&0xffu)<<(8u*r.a2);
                    if(!t.m->npcBytes1Set){t.m->npcBytes1=localCreatureAddon(t.m->spawnId,t.m->entry)?localCreatureAddon(t.m->spawnId,t.m->entry)->standState:0u;t.m->npcBytes1Set=true;}
                    if(r.action==kLocalSmartActionSetUnitBytes1)t.m->npcBytes1|=bits;else t.m->npcBytes1&=~bits;
                }
                break;
            // SMART_ACTION_SET / ADD / REMOVE_DYNAMIC_FLAG on UNIT_DYNAMIC_FLAGS.
            case kLocalSmartActionSetDynamicFlag:for(const auto& t:targets)if(t.m)t.m->npcDynamicFlags=r.a1;break;
            case kLocalSmartActionAddDynamicFlag:for(const auto& t:targets)if(t.m)t.m->npcDynamicFlags|=r.a1;break;
            case kLocalSmartActionRemoveDynamicFlag:for(const auto& t:targets)if(t.m)t.m->npcDynamicFlags&=~r.a1;break;
            case kLocalSmartActionSetSheath:case kLocalSmartActionSetActive:
            case kLocalSmartActionRemoveAurasByType:
            // P20 SMART_ACTION_SET_FLY (on the script's own creature, IsSmart): SmartAI::SetFly - Unit::SetCanFly(fly) (its
            // SetDisableGravity(fly) is commented out), speed / 100 as Unit::SetSpeed(MOVE_RUN) when given, then
            // Unit::SetDisableGravity(disableGravity) - SMSG_SPLINE_MOVE_SET_FLYING / UNSET_FLYING and
            // SMSG_SPLINE_MOVE_GRAVITY_DISABLE / ENABLE to the set, or SMSG_MOVE_SET_CAN_FLY / SMSG_MOVE_GRAVITY_DISABLE / ENABLE
            // to the character whose client controls it (a possessed creature, a driven vehicle: IsClientControlled), whose
            // client acknowledges with MSG_MOVE_UPDATE_CAN_FLY / MSG_MOVE_GRAVITY_CHNG to the others (the UnitMovement record).
            case kLocalSmartActionSetFly:
                npcHoldScriptMove(n,kLocalMoveCanFly,r.a1!=0);
                if(r.a2)n.npcRunSpeedRate=std::clamp(float(r.a2)/100.f,0.f,50.f);
                npcHoldScriptMove(n,kLocalMoveDisableGravity,r.a3!=0);
                break;
            // P20 SMART_ACTION_SET_SWIM: SmartAI::SetSwim - Creature::SetSwim(swim) (SMSG_SPLINE_MOVE_START_SWIM / STOP_SWIM).
            case kLocalSmartActionSetSwim:npcHoldScriptMove(n,kLocalMoveSwimming,r.a1!=0);break;
            // P20 SMART_ACTION_SET_HOVER: Unit::SetHover(state) on every unit target - a creature's SMSG_SPLINE_MOVE_SET_HOVER /
            // UNSET_HOVER. Every smart_scripts row of it in 4e80596 targets the creature itself (SMART_TARGET_SELF).
            case kLocalSmartActionSetHover:for(const auto& t:targets)if(t.m)npcHoldScriptMove(*t.m,kLocalMoveHover,r.a1!=0);break;
            case kLocalSmartActionSetMovementFlags:
            // 2.66: the virtual item display and the environment-update state.
            case kLocalSmartActionNoEnvironmentUpdate:
                break;
            default:break;
        }
        (void)var0;(void)var1;
        if(retry) {
            // RetryLater: the row is re-armed for the next loop without a new
            // chance roll and may run again (runOnce cleared).
            if(!fromList){smartTimer(n,index)=1200;n.npcSpellDoneMask.reset(index);}
            return false;
        }
        if(r.link&&r.link!=r.row&&!fromList&&depth<8) {
            const auto rows=smartRows(n);size_t j=0;
            for(const auto* l=rows.first;l!=rows.second;++l,++j)if(l->row==r.link) {
                if(l->event==kLocalSmartEventLink)smartProcessEvent(n,j,*l,invoker,players,silenced,stunned,depth+1);
                break;
            }
        }
        return true;
    }
    /// SmartScript::SetPhase, then the EVENT_PHASE_CHANGE rows whose mask
    /// holds the new phase.
    void smartSetPhase(LocalRealmNpc& n,uint32_t phase,const std::vector<LocalRealmPlayer*>& players) {
        const uint8_t before=n.smartPhase;
        n.smartPhase=uint8_t(std::min<uint32_t>(phase,12));
        if(n.smartPhase!=before)smartFireEvents(n,kLocalSmartEventEventPhaseChange,0,players);
    }
    /// SmartScript::OnReset: phase 0 (unless SET_EVENT_FLAG_RESET forbade it),
    /// timers re-armed and runOnce cleared except DONT_RESET rows, the RESET
    /// rows, then the invoker and the counters cleared.
    void smartOnReset(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
        smartInit(n,true);
        smartFireEvents(n,kLocalSmartEventReset,0,players);
        n.smartInvoker=0;n.smartCounters.clear();
    }
    /// SmartAI::EnterEvadeMode's script side. With DISABLE_EVADE only the EVADE
    /// rows run and the creature keeps its state; otherwise EVADE, then - the
    /// creature being home at once here - SmartAI::JustReachedHome: OnReset and
    /// the REACHED_HOME rows. Returns whether the creature really evades.
    bool smartEvade(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
        if(n.scriptActorId||!n.npcSpellTimerInitialized||!smartRowsUsable(n))return true;
        smartFireEvents(n,kLocalSmartEventEvade,0,players);
        if(n.npcEvadeDisabled)return false;
        // SmartAI::EnterEvadeMode: an escorting creature returns to its last
        // point (SMART_ESCORT_RETURNING) and resumes the path with its script
        // state intact; a following one resets its script and keeps following;
        // otherwise the way home, OnReset and JustReachedHome.
        npcSummonEvaded(n,players);
        if(n.escortActive){n.escortReturning=true;return true;}
        if(n.followGuid){smartOnReset(n,players);return true;}
        smartOnReset(n,players);
        smartFireEvents(n,kLocalSmartEventReachedHome,0,players);
        return true;
    }
    /// ThreatMgr::ModifyThreatByPercent.
    void modifyThreatPct(LocalRealmNpc& n,uint64_t guid,int32_t pct) {
        for(auto& e:n.threat)if(e.guid==guid)e.amount=uint64_t(std::max<int64_t>(0,int64_t(e.amount)*(100+pct)/100));
    }
    /// Unit::ApplySpellImmune(source, op, value, apply) on a creature.
    static void npcApplyImmunity(LocalRealmNpc& n,uint32_t type,uint32_t value,bool apply) {
        switch(type) {
            case 2:if(apply)n.npcSchoolImmunity|=uint8_t(value&127u);else n.npcSchoolImmunity&=uint8_t(~value);break;
            case 3:if(apply)n.npcDamageImmunity|=uint8_t(value&127u);else n.npcDamageImmunity&=uint8_t(~value);break;
            case 5:if(value<32){if(apply)n.npcMechanicImmunity|=1u<<value;else n.npcMechanicImmunity&=~(1u<<value);}break;
            case 6:
                if(apply){if(std::find(n.npcSpellImmunity.begin(),n.npcSpellImmunity.end(),value)==n.npcSpellImmunity.end()&&n.npcSpellImmunity.size()<16)n.npcSpellImmunity.push_back(value);}
                else std::erase(n.npcSpellImmunity,value);
                break;
            default:break;
        }
    }
    /// SET/ADD/REMOVE_POWER (Unit::SetPower) on a creature's mana or a
    /// character's own resource when the power type is its resource.
    void smartSetPower(const SmartUnit& t,uint32_t powerType,uint32_t amount,int mode) {
        if(t.m) {
            // F8 Unit::SetPower(POWER_ENERGY) of a vehicle hull whose kit runs on energy (Water Terror's Set Energy To 100): the kit's
            // vehiclePower, up to its maximum; a creature with no energy kit has no pool here.
            if(powerType==3) {
                const auto* kit=t.m->vehicleId?content->vehicleKitFor(t.m->vehicleId,localVehicleBarEntry(*t.m)):nullptr;
                if(kit&&kit->powerType==LocalVehiclePowerType::Energy) {
                    const int64_t current=t.m->vehiclePower;
                    const int64_t next=mode==0?int64_t(amount):mode==1?current+int64_t(amount):current-int64_t(amount);
                    t.m->vehiclePower=uint32_t(std::clamp<int64_t>(next,0,int64_t(kit->maxPower)));
                }
                return;
            }
            if(powerType!=0||!t.m->npcManaReady)return;
            const int64_t current=t.m->npcMana;
            const int64_t next=mode==0?int64_t(amount):mode==1?current+int64_t(amount):current-int64_t(amount);
            t.m->npcMana=uint32_t(std::clamp<int64_t>(next,0,t.m->npcMaxMana));
        } else if(t.p) {
            if(powerType!=uint32_t(t.p->resourceType))return;
            const int64_t current=t.p->mana;
            const int64_t next=mode==0?int64_t(amount):mode==1?current+int64_t(amount):current-int64_t(amount);
            t.p->mana=uint32_t(std::clamp<int64_t>(next,0,t.p->maxMana));
        }
    }
    /// SMART_ACTION_TALK: the talker is the creature itself (target none /
    /// self / a player / useTalkTarget) or the first creature target; the text
    /// group of the talker's entry is spoken to the talk target (the invoker
    /// without one). 2.38: the duration arms the script's text timer (the
    /// TEXT_OVER rows), the delay defers the speech (CreatureAI::Talk).
    void smartTalk(LocalRealmNpc& n,const LocalNpcSpellProfile& r,const std::vector<SmartUnit>& targets,uint64_t invoker,const std::vector<LocalRealmPlayer*>& players) {
        const LocalRealmNpc* talker=r.target==kLocalSmartTargetNone?&n:nullptr;
        const LocalRealmPlayer* talkTarget=nullptr;
        for(const auto& t:targets) {
            if(t.m){if(r.a3){talker=&n;}else talker=t.m;break;}
            if(t.p){talker=&n;talkTarget=t.p;break;}
        }
        if(!talkTarget)talkTarget=player(invoker,players);
        if(!talker)return;
        // 2.49: SmartScript reads uint8(textGroupID) (SmartScript.cpp:253); a
        // group creature_text does not name fails TextExist and does nothing.
        const uint8_t group=uint8_t(r.a1);
        if(!content->creatureText(talker->entry,group))return;
        n.smartTalkerEntry=talker->entry;n.smartTextGroup=group;n.smartTextTimerMs=r.a2;n.smartTextTimerActive=true;
        if(r.a4) {
            if(n.smartPendingTalks.size()<16)n.smartPendingTalks.push_back({r.a4,group,talker->guid,talkTarget?talkTarget->guid:0});
            return;
        }
        smartSpeak(talker->guid,group,talkTarget?talkTarget->guid:0,players);
    }
    /// SMART_ACTION_CALL_KILLEDMONSTER: Player::RewardPlayerAndGroupAtEvent
    /// (creature, player) for the loot recipient (target none/self) or each
    /// player target: KilledMonsterCredit for the player and the living party
    /// members within the group reward distance (74 yd) of that player - the
    /// objective credit of a kill of the entry without a kill.
    void smartKilledMonster(LocalRealmNpc& n,const LocalNpcSpellProfile& r,const std::vector<SmartUnit>& targets,uint64_t invoker,const std::vector<LocalRealmPlayer*>& players) {
        // The portal owner's death handler already resolved this objective.
        if(r.a1==banishment::Credit && banishment::demon(n.entry))return;
        (void)invoker;
        std::vector<LocalRealmPlayer*> rewarded;
        const auto withGroup=[&](LocalRealmPlayer* p){
            if(!p)return;
            const auto group=partyOf(p->guid);
            for(auto* member:players)if(member&&(member==p||(group&&partyOf(member->guid)==group&&!member->dead&&member->mapId==p->mapId&&member->instanceId==p->instanceId&&distance2(member->x,member->y,member->z,p->x,p->y,p->z)<=74*74)))
                if(std::find(rewarded.begin(),rewarded.end(),member)==rewarded.end())rewarded.push_back(member);
        };
        if(r.target==kLocalSmartTargetNone||r.target==kLocalSmartTargetSelf)withGroup(player(n.lootOwner,players));
        else for(const auto& t:targets)if(t.p)withGroup(t.p);
        for(auto* p:rewarded)npcKillCredit(*p,r.a1);
    }
    /// 2.62 SMART_ACTION_CALL_AREAEXPLOREDOREVENTHAPPENS (15): each player
    /// target's Player::AreaExploredOrEventHappens(quest).
    /// SMART_ACTION_CALL_GROUPEVENTHAPPENS (26): Player::GroupEventHappens(quest,
    /// creature) - the party members that have not released a corpse and are
    /// in reach of the creature (IsAtGroupRewardDistance: the same map and
    /// instance, anywhere in a dungeon, else 74 yd), or the player alone.
    /// The credit joins the ordered pending commits (kLocalPendingQuestEvent).
    void smartQuestEvent(const LocalRealmNpc& n,const LocalNpcSpellProfile& r,const std::vector<SmartUnit>& targets,const std::vector<LocalRealmPlayer*>& players) {
        if(!r.a1)return;
        std::vector<const LocalRealmPlayer*> credited;
        const auto add=[&](const LocalRealmPlayer* p){if(p&&std::find(credited.begin(),credited.end(),p)==credited.end())credited.push_back(p);};
        const auto inReach=[&](const LocalRealmPlayer& p){
            if(p.ghost||p.mapId!=n.mapId||p.instanceId!=n.instanceId)return false;
            return n.instanceId!=0||distance2(p.x,p.y,p.z,n.x,n.y,n.z)<=74.f*74.f;};
        for(const auto& t:targets) {
            // SMART_ACTION_CALL_AREAEXPLOREDOREVENTHAPPENS' special handling for vehicles: every character seated in the
            // target creature's kit (Vehicle::Seats) gets the event (Let's Go Surfing Now, Cold Water Lunge 27924).
            if(t.m&&r.action==kLocalSmartActionCallAreaExploredOrEventHappens) {
                for(const auto* p:players)if(p&&p->vehicleGuid==t.m->guid)add(p);
                continue;
            }
            if(!t.p)continue;
            const auto group=r.action==kLocalSmartActionCallGroupEventHappens?partyOf(t.p->guid):0;
            if(!group){add(t.p);continue;}
            for(const auto* member:players)if(member&&partyOf(member->guid)==group&&inReach(*member))add(member);
        }
        for(const auto* p:credited) {
            pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|(r.a1&~kLocalPendingQuestEvent),0,1});
            LOG_INFO("[LOCAL_SMART] quest event player=",p->guid," quest=",r.a1);
        }
    }
    /// 2.63 Creature::UpdateEntry(entry, data, updateLevel) with updateAI
    /// false: the template's name, model, faction, npc and unit flags, level
    /// (updateLevel) and health (the previous health, capped by the new
    /// maximum), full mana (SelectLevel) and the initial react state; the
    /// SmartAI rows stay those of the entry it was initialized with. A
    /// respawn rebuilds the creature from its spawn, i.e. its original entry.
    void npcUpdateTemplate(LocalRealmNpc& m,uint32_t entry,bool updateLevel) {
        const auto* d=content->npc(entry);if(!d||m.dead)return;
        if(!m.smartScriptEntry)m.smartScriptEntry=m.entry;
        m.entry=entry;m.displayId=d->displayId;m.name=d->name;m.hostile=d->hostile;m.questGiver=d->questGiver;
        m.npcFlagsOverridden=false;m.npcFlagsOverride=0;
        applyNpcServiceFlags(m,*d,npcBaseFlags(*d),false);
        if(updateLevel)m.level=d->level;
        const auto* rolled=localCreatureLevelOrTemplate(m.entry,m.level); // 4.1039; 4.1138 the kept level of a new template
        m.maxHealth=rolled?rolled->health:d->health;if(m.health>m.maxHealth)m.health=m.maxHealth;
        m.soloScaled=m.soloInstance=false;m.soloHealthBonus=0;m.soloHealthPermille=m.soloDamagePermille=0; // Solo-Balance: the new template starts unscaled (the next tick decides)
        m.npcFactionOverride=0;m.npcUnitFlagsOverride=false;m.npcUnitFlags=0;m.npcUnitFlags2=0;m.npcReactState=255;
        m.npcManaReady=false;
        LOG_INFO("[LOCAL_SMART] update template npc=",m.guid," entry=",entry," level=",unsigned(m.level));
    }
    /// Player::KilledMonsterCredit(entry): the kill objective and NpcKill
    /// script triggers of the entry, no experience.
    /// 2.77: the triggered spell of a PERIODIC_TRIGGER_SPELL_WITH_VALUE aura,
    /// its direct damage set to the aura amount (every base point is the
    /// amount; the triggered spell has a single damage effect and no die).
    std::optional<LocalSpellDefinition> npcTriggerWithValue(const LocalSpellDefinition* aura,const LocalSpellDefinition& triggered,int32_t rolled=-1) const {
        if(!aura||!aura->npcPeriodicTriggerHasValue)return std::nullopt;
        // SpellEffectInfo::CalcBaseValue keeps the triggered spell's die on top
        // of amount - 1: the same spread above the amount.
        auto copy=triggered;const uint32_t value=uint32_t(std::max(0,rolled>=0?rolled:aura->npcPeriodicTriggerValue)); // 4.1461 the buff's rolled amount
        copy.damageMax=value+(triggered.damageMax>triggered.damage?triggered.damageMax-triggered.damage:0u);copy.damage=value;
        // P14 F5 a mana burn takes the value as its amount (Spell Absorption 41039: CastCustomSpell BasePoints0 = amount x charges).
        if(copy.npcPowerBurn.set&&aura->npcAbsorbCharges){copy.npcPowerBurn.low=int32_t(value);copy.npcPowerBurn.high=copy.npcPowerBurn.low;copy.npcPowerBurn.perLevel=0;copy.npcPowerBurn.scales=false;}
        return copy;
    }
    /// 2.76: Spell::EffectKillCredit for every living player within the
    /// effect radius of the caster (TARGET_UNIT_SRC_AREA_ENTRY).
    // SPELL_AURA_PERIODIC_HEAL at TARGET_UNIT_MASTER: the heal over time on the owning character of the caster (an ally
    // or pet summon), on the master's periodic heal list - it ticks without its caster (AuraEffect::HandlePeriodicHealAurasTick
    // reads no caster for a plain heal), for the spell's duration or, permanent (Stone Healing 32253), indefinitely. A recast
    // refreshes the held one. Deviations: a permanent heal also ticks at full health (AC skips those ticks; nothing is healed
    // either way), and the held heal is not saved across a logout.
    void npcMasterPeriodicHeal(const LocalRealmNpc& n,const LocalSpellDefinition& d,LocalRealmPlayer& master) {
        const uint32_t duration=d.durationMs?d.durationMs:std::numeric_limits<uint32_t>::max();
        const uint32_t interval=d.npcMasterHealIntervalMs;
        PeriodicHeal aura{n.guid,master.guid,d.id,duration,interval,interval,d.npcMasterHealAmount,master.mapId,master.instanceId};
        auto held=std::find_if(periodicHeals.begin(),periodicHeals.end(),[&](const auto& h){return h.owner==n.guid&&h.target==master.guid&&h.spell==d.id;});
        if(held!=periodicHeals.end()){*held=aura;return;}
        if(periodicHeals.size()>=MaxPeriodicHeals||
           std::count_if(periodicHeals.begin(),periodicHeals.end(),[&](const auto& h){return h.target==master.guid;})>=long(MaxPeriodicHealsPerTarget))return;
        periodicHeals.push_back(aura);
        LOG_INFO("[LOCAL_NPC_MASTER_HEAL] npc=",n.guid," master=",master.guid," spell=",d.id," amount=",d.npcMasterHealAmount," every=",interval);
    }
    void npcAreaKillCreditAt(float x,float y,float z,uint32_t mapId,uint32_t instanceId,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
        const float r=d.npcAreaKillCreditRadius;
        for(auto* p:players)if(p&&!p->dead&&p->health&&p->mapId==mapId&&p->instanceId==instanceId&&distance2(p->x,p->y,p->z,x,y,z)<=r*r)npcKillCredit(*p,d.npcAreaKillCredit);
    }
    /// P16 the generator's destAreaKill: Spell::SelectImplicitCasterDestTargets' TARGET_DEST_DB point (the spell_target_position row
    /// on the caster's map, else the caster's own position), SearchAreaTargets' TARGET_UNIT_DEST_AREA_ENTRY without a condition list
    /// (every unit whose 2D distance to the point is within the radius, Spell.cpp:9204) and Spell::EffectInstaKill on each living one:
    /// Unit::DealDamage of its whole health, NODAMAGE (no absorb, no resist) - the characters, their pets, the creatures (the caster
    /// too, standing there), each after its SMSG_SPELLINSTAKILLLOG to the caster's set (P20 LAN272); the visibility check
    /// (WorldObject::CanSeeOrDetect: phases) is not made.
    void npcDestAreaKill(LocalRealmNpc& n,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
        float x=n.x,y=n.y;
        if(d.npcDestDb&&d.npcDestDbMap==n.mapId){x=d.npcDestDbX;y=d.npcDestDbY;}
        const float r2=d.npcDestAreaKillRadius*d.npcDestAreaKillRadius;
        const auto within=[&](float ux,float uy){return (ux-x)*(ux-x)+(uy-y)*(uy-y)<=r2;};
        const uint32_t mapId=n.mapId,instanceId=n.instanceId;const uint64_t caster=n.guid;
        std::vector<uint64_t> creatures,owned;
        for(const auto& m:npcs)if(m.guid!=caster&&!m.dead&&m.health&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==mapId&&m.instanceId==instanceId&&within(m.x,m.y))creatures.push_back(m.guid);
        for(const auto& v:pets)if(!v.dead&&v.health&&v.mapId==mapId&&v.instanceId==instanceId&&within(v.x,v.y))owned.push_back(v.guid);
        for(auto* p:players)if(p&&!p->dead&&p->health&&!p->ghost&&p->mapId==mapId&&p->instanceId==instanceId&&within(p->x,p->y)) {
            LOG_INFO("[LOCAL_SMART] instakill npc=",caster," spell=",d.id," player=",p->guid);
            if(std::none_of(p->statAuras.begin(),p->statAuras.end(),[](const auto& a){return a.spellId==27827u&&a.remainingMs;}))setNotice(kLocalNoticeInstakillLog,p->guid,caster,d.id,n); // P20 LAN272 SMSG_SPELLINSTAKILLLOG
            npcAuraDamage(n,*p,d.id,1u,p->health,players,true,false); // an instant kill: never scaled
        }
        for(const uint64_t g:owned)if(auto* v=pet(g);v&&!v->dead&&v->health){setNotice(kLocalNoticeInstakillLog,v->guid,caster,d.id,n);damagePetByNpc(*v,n,v->health,players,LocalMeleeOutcome::Hit,d.id,1u,true);}
        for(const uint64_t g:creatures)if(auto* m=npc(g);m&&!m->dead&&m->health) {
            LOG_INFO("[LOCAL_SMART] instakill npc=",caster," spell=",d.id," creature=",g);
            setNotice(kLocalNoticeInstakillLog,m->guid,caster,d.id,n); // P20 LAN272 SMSG_SPELLINSTAKILLLOG
            killNpcByNpc(*m,n,players);
        }
        if(!n.dead&&n.health&&within(n.x,n.y)){setNotice(kLocalNoticeInstakillLog,n.guid,caster,d.id,n);npcKillSelf(n,players);}
    }
    /// 4.1414 Spell::EffectQuestClear for a player: each named quest the character ever took leaves the log (its source
    /// item taken, Player::TakeQuestSourceItem) and the rewarded set.
    void npcClearQuests(LocalRealmPlayer& p,const LocalSpellDefinition& d) {
        for(uint8_t i=0;i<d.npcClearQuestCount;++i) {
            const uint32_t quest=d.npcClearQuests[i];
            const auto before=p.quests.size();
            const bool active=std::any_of(p.quests.begin(),p.quests.end(),[&](const auto& q){return q.id==quest&&q.status!=LocalQuestStatus::Rewarded;});
            std::erase_if(p.quests,[&](const auto& q){return q.id==quest;});
            if(p.quests.size()==before)continue;
            if(active)if(const auto* def=content->quest(quest);def&&def->startItem.itemId&&!def->startItemKeep&&totalItem(p,def->startItem.itemId))
                removeItem(p,def->startItem.itemId,std::min<uint32_t>(std::max<uint32_t>(1,def->startItem.count),totalItem(p,def->startItem.itemId)));
            LOG_INFO("[LOCAL_SMART] clearquest player=",p.guid," quest=",quest);
        }
    }
    /// 4.1807 Spell::EffectLearnSpell for a player: Player::learnSpell of each named profession recipe (the recipe book, as a recipe
    /// item or a quest's reward spell teaches it); one already known, an unknown one or a full book keeps nothing.
    void npcLearnSpells(LocalRealmPlayer& p,const LocalSpellDefinition& d) {
        for(uint8_t i=0;i<d.npcLearnSpellCount;++i) {
            const uint32_t spell=d.npcLearnSpells[i];
            if(!spell||!content->recipe(spell)||std::binary_search(p.knownRecipes.begin(),p.knownRecipes.end(),spell)||
               p.knownRecipes.size()>=LocalGameplay::MaxRecipes)continue;
            p.knownRecipes.insert(std::lower_bound(p.knownRecipes.begin(),p.knownRecipes.end(),spell),spell);
            LOG_INFO("[LOCAL_SMART] learnspell player=",p.guid," recipe=",spell);
        }
        // F3 round 5 Spell::EffectSkill (SPELL_EFFECT_SKILL_STEP): Player::SetSkill(skill, step, max(1, value), step x 75) - a skill the player lacks
        // starts at 1 with the rank's cap (Apprentice Fishing 7733: step 1, cap 75); a known one only raises its cap, never its value.
        if(d.npcSkillStepSkill&&d.npcSkillStep) {
            const uint16_t cap=uint16_t(std::min<uint32_t>(uint32_t(d.npcSkillStep)*75u,450u));
            const auto known=std::find_if(p.professions.begin(),p.professions.end(),[&](const LocalProfessionSkill& s){return s.skillId==d.npcSkillStepSkill;});
            if(known==p.professions.end()){if(p.professions.size()<LocalGameplay::MaxProfessions)p.professions.push_back({d.npcSkillStepSkill,1,cap,0});}
            else if(known->max<cap)known->max=cap;
            LOG_INFO("[LOCAL_SMART] skillstep player=",p.guid," skill=",d.npcSkillStepSkill," step=",unsigned(d.npcSkillStep));
        }
    }
    void npcKillCredit(const LocalRealmPlayer& p,uint32_t entry) {
        if(!entry)return;
        pendingScriptCommits.push_back({p.guid,entry,0,1});
        LOG_INFO("[LOCAL_SMART] killcredit player=",p.guid," entry=",entry);
    }
    /// Unit::Kill(me, me): the creature dies by its script. With a loot
    /// recipient the death rewards as a kill by that player does; without
    /// one it is a plain death (no loot, no experience), the DEATH rows run.
    void npcKillSelf(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
        if(n.dead)return;
        const auto* def=content->npc(n.entry);if(!def)return;
        n.npcDiePending=false;
        if(auto* credit=player(n.lootOwner,players);credit&&credit->mapId==n.mapId&&credit->instanceId==n.instanceId&&kill(n,*credit,players))return;
        npcCancelChannelOrCast(n);n.health=0;n.dead=true;n.combatEpoch=allocateNpcEpoch();n.targetGuid=0;n.threat={};
        n.snares.clear();releaseNpcControls(n);n.diminishing.clear();n.damageAuras.clear();n.stormstrikeAuras.clear();
        n.lootable=false;n.lootOwner=0;
        npcSummonerDied(n,players);
        smartFireEvents(n,kLocalSmartEventDeath,0,players);
        localResetNpcSpellState(n);npcClearBuffs(n);
        n.respawnTimer=npcDeathRespawn(n,def);respawnAt[n.guid]=now+n.respawnTimer;
        creatureAIDied(n,n.guid,players); // 3.03 Unit::Kill(me, me)
        bossEvent(n,kLocalBossFlagDeath,players);
        for(auto* p:players)if(p) {
            if(p->attackTarget==n.guid)p->attackTarget=0;
            if(p->rangedTarget==n.guid)localStopRangedAuto(*p);
            if(p->comboTarget==n.guid)clearLocalCombo(*p);
        }
        emitCombatEvent(localDeathProcEvent(n.guid,n.mapId,n.instanceId,false,n.level),players);
        LOG_INFO("[LOCAL_SMART] die npc=",n.guid," entry=",n.entry);
    }
    /// Creature::DespawnOrUnsummon's ForcedDespawn: the creature dies without
    /// a kill (no DEATH rows, no loot), the corpse goes at once
    /// (RemoveCorpse: the CORPSE_REMOVED rows with the respawn delay), and it
    /// respawns after the forced timer or its template's delay.
    void npcForceDespawn(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
        const auto* def=content->npc(n.entry);if(!def)return;
        n.npcDespawnPending=false;
        // P14 F5 spell_dtk_raise_dead_aura HandleEffectRemove: DespawnOrUnsummon(1 ms), then SummonCreature(Risen Drakkari Warrior, the owner's spot).
        if(const uint32_t raised=std::exchange(n.npcRaiseDeadEntry,0u))npcSummon(n,raised,n.x,n.y,n.z,n.orientation,kLocalSummonManual,0,0,false,players);
        // Creature::DespawnOrUnsummon on a temporary summon: UnSummon.
        if(n.npcSummonType){npcUnsummon(n,players);return;}
        npcSummonerDied(n,players);
        if(!n.dead) {
            npcCancelChannelOrCast(n);n.health=0;n.dead=true;n.combatEpoch=allocateNpcEpoch();n.targetGuid=0;n.threat={};
            n.snares.clear();releaseNpcControls(n);n.diminishing.clear();n.damageAuras.clear();n.stormstrikeAuras.clear();
            localResetNpcSpellState(n);npcClearBuffs(n);
            for(auto* p:players)if(p) {
                if(p->attackTarget==n.guid)p->attackTarget=0;
                if(p->rangedTarget==n.guid)localStopRangedAuto(*p);
                if(p->comboTarget==n.guid)clearLocalCombo(*p);
            }
        }
        n.lootable=false;n.lootOwner=0;n.lootCandidates.clear();
        const uint32_t respawn=n.npcDespawnRespawnSeconds?n.npcDespawnRespawnSeconds:uint32_t(npcRespawnDelay(n,def));
        n.npcDespawnRespawnSeconds=0;
        n.respawnTimer=float(respawn);respawnAt[n.guid]=now+respawn;
        n.npcDespawned=true;
        smartFireEvents(n,kLocalSmartEventCorpseRemoved,0,players,respawn);
        LOG_INFO("[LOCAL_SMART] despawn npc=",n.guid," entry=",n.entry," respawn=",respawn);
    }
    /// Unit::Kill(player, player) from KILL_UNIT: the character dies where it
    /// stands, credited to nobody.
    /// P20 Spell::EffectInstaKill's SMSG_SPELLINSTAKILLLOG (caster, victim, spell to the caster's set) ahead of a ported
    /// script's carried kill of a character: nothing at a dead one or one under Spirit of Redemption (27827).
    template<class At> bool instakillLog(const LocalRealmPlayer& victim,uint64_t caster,uint32_t spell,const At& at) {
        if(victim.dead||!victim.health||std::any_of(victim.statAuras.begin(),victim.statAuras.end(),[](const auto& a){return a.spellId==27827u&&a.remainingMs;}))
            return false;
        setNotice(kLocalNoticeInstakillLog,victim.guid,caster,spell,at);return true;
    }
    bool killPlayerByScript(LocalRealmPlayer& target,const std::vector<LocalRealmPlayer*>& players,uint64_t killer=0,uint32_t damage=0) {
        if(target.dead||!target.health)return false;
        const auto map=target.mapId,instance=target.instanceId;
        emitCombatEvent(localDeathProcEvent(target.guid,target.mapId,target.instanceId,true,target.level),players);
        if(target.dead||!target.health||target.mapId!=map||target.instanceId!=instance)return false;
        if(spiritOfRedemption(target,players))return false; // 4.833
        target.health=0;localStopRangedAuto(target);leaveLocalForm(target);clearLocalCombo(target);
        target.dead=true;recordPvpDeath(target,killer,damage);target.mountSpellId=0;target.deadTimer=0;target.attackTarget=0;
        if(killer){battlegroundKillScore(killer,target,players);honorableKill(killer,target,players);outdoorPlayerKilled(killer,target,players);partyKillLog(killer,target.guid,players);} // 4.890, 4.887, 4.932, P20 LAN268
        // P4 SPELL_AURA_CHANNEL_DEATH_ITEM of a character's Drain Soul on the character (spell_warl_drain_soul RemoveEffect,
        // AURA_REMOVE_BY_DEATH): the channelling warlock gets the item (6265) from a character above its gray level.
        for(const auto& a:npcPeriodic)if(a.target==target.guid&&a.remaining&&a.humanPeriodicGeneration)
            if(const auto* d=content->spell(a.spell);d&&d->channelProfile==8&&d->deathItem)
                if(const auto* owner=player(a.caster,players);owner&&owner->castChanneling&&owner->castingSpellId==a.spell&&
                   target.level>localProcGrayLevel(owner->level)&&pendingDeathItems.size()<MaxNpcs)
                    pendingDeathItems.push_back({owner->guid,d->id,d->deathItem,std::max<uint32_t>(1,d->deathItemCount)});
        // P4 spell_warl_seed_of_corruption_dummy::OnRemove (AURA_REMOVE_BY_DEATH): a character's seed on the character detonates.
        for(const auto& a:npcPeriodic)if(a.target==target.guid&&a.remaining&&a.seedRemaining&&a.humanPeriodicGeneration)
            if(const auto* warlock=player(a.caster,players);warlock&&!warlock->dead&&pendingSeedDetonations.size()<MaxNpcs*4)
                pendingSeedDetonations.push_back({warlock->guid,a.seedDetonation,target.mapId,target.instanceId,target.x,target.y,target.z});
        for(auto& a:npcPeriodic)if(a.target==target.guid&&a.remaining){npcControlEnded(a,&target);a.remaining=0;a.control=0;}
        target.harmfulAuras.clear();target.diminishing.clear();
        clearCast(target,LocalCastStatus::Interrupted);clearLocalTravelMotion(target);localCaptureCorpse(target);
        observePvpLifecycle(target);
        for(auto& m:npcs)if(m.targetGuid==target.guid){for(auto& e:m.threat)if(e.guid==target.guid)e={};selectThreatTarget(m,players);}
        return true;
    }
    /// SmartAI::KilledUnit: the creature-talk companion's KILL rows and the
    /// generated script's KILL rows (cooldown, playerOnly, creature entry).
    void npcKilledPlayer(LocalRealmNpc& n,LocalRealmPlayer& victim,const std::vector<LocalRealmPlayer*>& players) {
        achievementEvent(victim,LocalAchievementType::KilledByCreature,n.entry); // 4.880 Unit::Kill: KILLED_BY_CREATURE
        creatureTalk(n,LocalCreatureTalkEvent::Kill,&victim,0,players);
        smartFireEvents(n,kLocalSmartEventKill,victim.guid,players);
        creatureAIKilledUnit(n,victim.guid,players); // 3.03 KilledUnit
    }
    /// SmartScript::ProcessEvent's common gate for an event-driven or timed
    /// row: phase, runOnce; then the action.
    bool smartProcessEvent(LocalRealmNpc& n,size_t index,const LocalNpcSpellProfile& r,uint64_t invoker,
                           const std::vector<LocalRealmPlayer*>& players,bool silenced,bool stunned,unsigned depth=0,uint32_t var0=0,uint32_t var1=0) {
        if(!smartInPhase(n,r.phaseMask)||!smartInDifficulty(n,r))return false;
        if(r.once()&&n.npcSpellDoneMask.test(index))return false;
        return smartProcessAction(n,index,r,invoker,players,silenced,stunned,false,depth,var0,var1);
    }
    /// SmartScript::ProcessEventsFor: every row of the event, in order, with
    /// the event's own parameter checks (SmartScript::ProcessEvent). var0/var1
    /// carry the spell id and school (SPELLHIT), the damage or heal amount
    /// (DAMAGED, DAMAGED_TARGET, RECEIVE_HEAL), the data id and value
    /// (DATA_SET), the event id (TIMED_EVENT_TRIGGERED), the counter id
    /// (COUNTER_SET), the quest id (quests) or the respawn delay (CORPSE_REMOVED).
    // Model 40825/40828 at death. The summoner owns the credit, even if
    // another player landed the killing blow. No world-wide per-tick scan.
    void banishAtDeath(const LocalRealmNpc& victim,const std::vector<LocalRealmPlayer*>& players) {
        if(!victim.dead || !banishment::demon(victim.entry))return;
        for(const auto* owner:players) {
            if(!owner || owner->mapId!=victim.mapId || owner->instanceId!=victim.instanceId ||
               !banishment::active(*owner) || !localPhaseVisible(owner->phaseMask,victim.requiredPhaseMask,victim.excludedPhaseMask) ||
               (victim.npcPrivateOwner && victim.npcPrivateOwner!=owner->guid))continue;
            for(const auto& portal:npcs) {
                if(portal.npcSummoner!=owner->guid || !banishment::covers(portal,victim) ||
                   !localPhaseVisible(owner->phaseMask,portal.requiredPhaseMask,portal.excludedPhaseMask)) continue;
                npcKillCredit(*owner,banishment::Credit);
                break; // two overlapping portals of the same player count once
            }
        }
    }

    void smartFireEvents(LocalRealmNpc& n,uint32_t event,uint64_t invoker,const std::vector<LocalRealmPlayer*>& players,
                         uint32_t var0=0,uint32_t var1=0,unsigned depth=0) {
        if(event==kLocalSmartEventDeath && !n.scriptActorId)banishAtDeath(n,players);
        // 2.68: GameEventMgr::RunSmartAIScripts reaches dead creatures too.
        // and the SpellHit of a creature the same hit just killed (Spell::DoAllEffectOnTarget: DealSpellDamage,
        // then CreatureAI::SpellHit - the Armored Decoy's credit cast from the Explode Frost Wyrm that kills it).
        if(n.scriptActorId||(n.dead&&event!=kLocalSmartEventDeath&&event!=kLocalSmartEventCorpseRemoved&&
            event!=kLocalSmartEventGameEventStart&&event!=kLocalSmartEventGameEventEnd&&
            !(event==kLocalSmartEventSpellHit&&n.guid==npcSpellHitKilledGuid))||!smartRowsUsable(n)||depth>8)return;
        // A creature engaged in the tick it spawned in (AGGRO before its first
        // OnUpdate): SmartAI::InitializeAI / JustRespawned ran at creation, so
        // the script is initialised here first.
        if(!n.npcSpellTimerInitialized)smartEnsureInit(n,players);
        if(!n.npcSpellTimerInitialized)return;
        const auto rows=smartRows(n);size_t i=0;
        const bool stunned=localNpcStunned(n)||(npcUnitFlags(n)&kLocalUnitFlagStunned),silenced=localNpcSilenced(n)||(npcUnitFlags(n)&kLocalUnitFlagSilenced);
        const bool engaged=n.targetGuid||std::any_of(n.threat.begin(),n.threat.end(),[](const auto& e){return e.guid!=0;});
        for(const auto* r=rows.first;r!=rows.second;++r,++i) {
            if(r->event!=event)continue;
            // SmartScript::ProcessEventsFor: the row's conditions on the
            // invoker, the creature and its victim come before everything else.
            if(!smartConditionsHold(n,*r,invoker,players))continue;
            auto& timer=smartTimer(n,i);
            switch(event) {
                case kLocalSmartEventSpellHit:case kLocalSmartEventSpellHitTarget:
                    if(timer)continue;
                    if((r->p1&&r->p1!=localDisplaySpellId(var0))||(r->p2&&!(r->p2&var1)))continue;
                    timer=smartRoll(r->p3,r->p4);
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth,var0,var1);break;
                case kLocalSmartEventKill:{
                    if(timer)continue;
                    const auto* victim=player(invoker,players);
                    if(r->p3&&!victim)continue;
                    if(r->p4){const auto* creature=npc(invoker);if(victim||!creature||creature->entry!=r->p4)continue;}
                    timer=smartRoll(r->p1,r->p2);
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth);break;}
                case kLocalSmartEventDamaged:
                    if(timer)continue;
                    if(r->p5) {
                        // Health check mode: HealthBelowPctDamaged(rangeMin, damage) while engaged.
                        if(!engaged||!n.maxHealth)continue;
                        if(!(int64_t(n.health)-int64_t(var0)<int64_t(uint64_t(n.maxHealth)*std::min<uint32_t>(r->p5,100)/100)))continue;
                        smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth,var0);
                    } else {
                        if(var0>r->p2||var0<r->p1)continue;
                        timer=smartRoll(r->p3,r->p4);
                        smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth,var0);
                    }
                    break;
                case kLocalSmartEventDamagedTarget:case kLocalSmartEventReceiveHeal:
                    if(timer)continue;
                    if(var0>r->p2||var0<r->p1)continue;
                    timer=smartRoll(r->p3,r->p4);
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth,var0);break;
                // SMART_EVENT_GAME_EVENT_START / _END: the event id.
                case kLocalSmartEventGameEventStart:case kLocalSmartEventGameEventEnd:
                    if(r->p1!=var0)continue;
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth,var0);break;
                case kLocalSmartEventDataSet:
                    if(timer)continue;
                    if(r->p1!=var0||r->p2!=var1)continue;
                    timer=smartRoll(r->p3,r->p4);
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth,var0,var1);break;
                case kLocalSmartEventTimedEventTriggered:
                    if(r->p1!=var0)continue;
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth);break;
                case kLocalSmartEventCounterSet:
                    if(timer)continue;
                    if(r->p1!=var0||smartCounter(n,r->p1)!=r->p2)continue;
                    smartTimedAction(n,i,*r,r->p3,r->p4,invoker,players,silenced,stunned);break;
                case kLocalSmartEventAcceptedQuest:case kLocalSmartEventRewardQuest:
                    if(timer)continue;
                    if(r->p1&&var0!=r->p1)continue;
                    timer=smartRoll(r->p2,r->p3);
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth,var0);break;
                case kLocalSmartEventEventPhaseChange:
                    if(!smartInPhase(n,r->p1))continue;
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth);break;
                case kLocalSmartEventOocLos:case kLocalSmartEventIcLos:{
                    // hostilityMode (0 hostile, 1 not hostile, 2 any), maxDist,
                    // cooldownMin/Max, playerOnly; the unit is in line of sight.
                    if(timer)continue;
                    if((event==kLocalSmartEventOocLos)==engaged)continue;
                    const auto* who=player(invoker,players);if(!who)continue;
                    if(distance2(*who,n)>float(r->p2)*float(r->p2))continue;
                    if(!collision.isInLineOfSight(n.mapId,n.x,n.y,n.z+2,who->x,who->y,who->z+2,false))continue;
                    const bool hostile=npcTrigger(n)?(factionHostileFn&&factionHostileFn(*who,n)):npcCanAttack(*who,n);
                    if(!(r->p1==2||(r->p1==1&&!hostile)||(r->p1==0&&hostile)))continue;
                    timer=smartRoll(r->p3,r->p4);
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth);break;}
                // ---- 2.38 events
                case kLocalSmartEventSummonedUnit:case kLocalSmartEventSummonedUnitDies:case kLocalSmartEventSummonedUnitEvade:{
                    // creature entry (0 any), cooldownMin, cooldownMax; the summon is the invoker.
                    if(timer)continue;
                    const auto* summon=npc(invoker);if(!summon)continue;
                    if(r->p1&&summon->entry!=r->p1)continue;
                    timer=smartRoll(r->p2,r->p3);
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth);break;}
                case kLocalSmartEventSummonDespawned:
                    // entry (var0), cooldownMin, cooldownMax.
                    if(timer)continue;
                    if(r->p1&&r->p1!=var0)continue;
                    timer=smartRoll(r->p2,r->p3);
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth,var0);break;
                // ---- 2.39
                case kLocalSmartEventWaypointReached:case kLocalSmartEventWaypointEnded:
                    // pointId (0 any), pathId (0 any) against the creature's
                    // loaded path (Creature::GetWaypointPath), not the event's.
                    if((r->p1&&var0!=r->p1)||(r->p2&&n.patrolLoadedPath!=r->p2))continue;
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth,var0,var1);break;
                case kLocalSmartEventActionDone:
                    // eventId (DoAction's id), cooldownMin, cooldownMax.
                    if(timer)continue;
                    if(r->p1!=var0)continue;
                    timer=smartRoll(r->p2,r->p3);
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth,var0);break;
                case kLocalSmartEventCharmed:
                    // SmartScript SMART_EVENT_CHARMED: onRemove (param1) 1 fires as the charm ends, else as it begins
                    // (bvar == (onRemove != 1)); no invoker (SmartAI::OnCharmed passes none), no cooldown.
                    if((var0!=0)!=(r->p1!=1))continue;
                    smartProcessEvent(n,i,*r,0,players,silenced,stunned,depth,var0);break;
                case kLocalSmartEventPassengerBoarded:case kLocalSmartEventPassengerRemoved:
                    // cooldownMin, cooldownMax; the passenger is the invoker.
                    if(timer||!invoker)continue;
                    timer=smartRoll(r->p1,r->p2);
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth);break;
                // ---- 2.40
                case kLocalSmartEventGossipHello:
                    // filter 2 (reportUse only) never fires for a creature's hello.
                    if(r->p1==2)continue;
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth);break;
                case kLocalSmartEventGossipSelect:
                    // (menuId, optionId) exactly (SmartScript: sender / action).
                    if(r->p1!=var0||r->p2!=var1)continue;
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth,var0,var1);break;
                case kLocalSmartEventReceiveEmote:
                    // emoteId, cooldownMin, cooldownMax (SmartAI::ReceiveEmote).
                    if(timer)continue;
                    if(r->p1!=var0)continue;
                    timer=smartRoll(r->p2,r->p3);
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth,var0);break;
                case kLocalSmartEventMovementInform:
                    // movement type (0 any), point id (0 any), path id (0 any).
                    if((r->p1&&r->p1!=var0)||(r->p2&&r->p2!=var1))continue;
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth,var0,var1);break;
                case kLocalSmartEventEscortStart:
                    // SmartScript::ProcessEvent compares waypoint.pathID with the
                    // first point's id (the pin's own reading).
                    if(r->p2&&var0!=r->p2)continue;
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth,var0);break;
                case kLocalSmartEventEscortReached:case kLocalSmartEventEscortPaused:case kLocalSmartEventEscortResumed:
                case kLocalSmartEventEscortStopped:case kLocalSmartEventEscortEnded:
                    // pointId (0 any), pathId (0 any: GetPathId()).
                    if((r->p1&&var0!=r->p1)||(r->p2&&n.escortPathId!=r->p2))continue;
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth,var0,var1);break;
                case kLocalSmartEventTextOver:
                    // The text group exactly (group 0 is a group), the
                    // talker's creature entry (0 any).
                    if(var0!=r->p1||(r->p2&&var1!=r->p2))continue;
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth,var0);break;
                case kLocalSmartEventRespawn:
                    // P14 SmartScript::ProcessEvent: SMART_SCRIPT_RESPAWN_CONDITION_MAP (1) fires only on that map, _AREA (2)
                    // only where GetZoneId() is the row's area (the client map data's zone at the creature; unknown: no fire).
                    if(timer||(r->p1==1&&r->p2!=n.mapId))continue;
                    if(r->p1==2){const auto spot=areaZoneAt(n.mapId,n.x,n.y,n.z);if(!spot||spot->zone!=r->p3)continue;}
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth,var0,var1);break;
                default:
                    if(timer)continue; // cooldowns of the other event-driven rows (e.active)
                    smartProcessEvent(n,i,*r,invoker,players,silenced,stunned,depth,var0,var1);break;
            }
        }
    }
    /// SmartScript::ProcessTimedAction: the action, then the repeat timer.
    void smartTimedAction(LocalRealmNpc& n,size_t index,const LocalNpcSpellProfile& r,uint32_t repeatMin,uint32_t repeatMax,uint64_t invoker,
                          const std::vector<LocalRealmPlayer*>& players,bool silenced,bool stunned) {
        // SmartScript::ProcessTimedAction: conditions that do not hold
        // re-arm the row in 5 s (RecalcTimer(5000, 5000)).
        if(!smartConditionsHold(n,r,invoker,players)){smartTimer(n,index)=5000;return;}
        const bool ok=smartProcessEvent(n,index,r,invoker,players,silenced,stunned);
        // ProcessTimedAction's RecalcTimer follows ProcessAction even when a cast
        // failed: the repeat overwrites RetryLater's 1200 ms.
        (void)ok;smartTimer(n,index)=smartRoll(repeatMin,repeatMax);
    }
    /// Unit::IsInRange with both object sizes (combat reaches) added to both bounds.
    bool npcInRange(const LocalRealmNpc& n,const LocalRealmPlayer& p,float minRange,float maxRange) const {
        const float size=localCreatureCombatReach(content->npc(n.entry))+kLocalDefaultCombatReach;
        const float d2=distance2(p,n);const float lo=minRange+size,hi=maxRange+size;
        if(d2<lo*lo)return false;return d2<hi*hi;
    }
    /// SmartAI::MoveInLineOfSight for the players near a scripted creature:
    /// the OOC_LOS / IC_LOS rows once per player within the sight distance
    /// (Creature::m_SightDistance, SET_SIGHT_DIST; the default 50 yd) - the
    /// rows' own cooldowns pace them.
    void smartLineOfSight(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players,bool engaged) {
        const auto rows=smartRows(n);
        const uint32_t event=engaged?kLocalSmartEventIcLos:kLocalSmartEventOocLos;
        bool any=false;for(const auto* r=rows.first;r!=rows.second;++r)if(r->event==event){any=true;break;}
        if(!any)return;
        const float sight=n.npcSightDistance?float(n.npcSightDistance):50.f;
        for(auto* p:players)if(p&&!p->dead&&p->health&&p->mapId==n.mapId&&p->instanceId==n.instanceId&&distance2(*p,n)<=sight*sight)
            smartFireEvents(n,event,p->guid,players);
    }
    /// SmartScript::OnUpdate / UpdateTimer for one creature. `engaged` follows
    /// IsEngaged (a victim). Returns true when anything changed.
    bool smartUpdate(LocalRealmNpc& n,const LocalNpcDefinition& def,uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players,
                     bool engaged,LocalRealmPlayer* victim,bool silenced,bool stunned) {
        if(n.scriptActorId)return false;
        // 2.39: a creature without rows of its own still runs the timed list
        // another script handed it (SetScript9 on a creature target).
        if(!smartRowsUsable(n)){if(!n.smartListId)return false;return smartUpdateList(n,elapsedMs,players,engaged,silenced,stunned);}
        if(!n.npcSpellTimerInitialized)smartEnsureInit(n,players);
        if(!n.npcRangeInit)smartInitRangeMode(n);
        const auto rows=smartRows(n);size_t i=0;bool changed=false;
        const bool castingBar=n.npcCastingSpellId&&(!n.npcSpellLaunched||n.npcChanneling);
        for(const auto* r=rows.first;r!=rows.second;++r,++i) {
            if(r->event==kLocalSmartEventLink)continue;
            if(!smartInPhase(n,r->phaseMask)||!smartInDifficulty(n,*r))continue;
            if(r->event==kLocalSmartEventUpdateIc&&!engaged)continue;
            if(r->event==kLocalSmartEventUpdateOoc&&engaged)continue;
            auto& timer=smartTimer(n,i);
            if(timer){timer-=std::min(timer,elapsedMs);changed=true;if(timer)continue;}
            if(!smartTimedEvent(r->event)&&r->event!=kLocalSmartEventTargetManaPct&&r->event!=kLocalSmartEventFriendlyMissingBuff&&
               r->event!=kLocalSmartEventTargetBuffed&&r->event!=kLocalSmartEventIsBehindTarget&&r->event!=kLocalSmartEventNearPlayers&&
               r->event!=kLocalSmartEventNearPlayersNegation&&r->event!=kLocalSmartEventNearUnit&&r->event!=kLocalSmartEventNearUnitNegation&&r->event!=kLocalSmartEventHasAura&&r->event!=kLocalSmartEventManaPct&&
               r->event!=kLocalSmartEventHealthPct&&r->event!=kLocalSmartEventTargetHealthPct&&r->event!=kLocalSmartEventVictimCasting&&
               r->event!=kLocalSmartEventFriendlyHealth&&r->event!=kLocalSmartEventFriendlyIsCc&&r->event!=kLocalSmartEventDistanceCreature&&r->event!=kLocalSmartEventDistanceGameObject)continue; // event-driven rows: their cooldown ran down (e.active)
            // UpdateTimer: a cast row due while a cast bar runs is RaisePriority'd.
            if(r->casts()&&castingBar&&!(r->castFlags()&kLocalSmartCastInterruptPrevious)){timer=1200;continue;}
            // One cast or missile in flight at a time: a row due while a
            // missile flies stays due until it lands (its timer is not spent).
            if(r->casts()&&n.npcCastingSpellId&&n.npcSpellLaunched&&!n.npcChanneling&&!(r->castFlags()&kLocalSmartCastTriggered))continue;
            if(r->once()&&n.npcSpellDoneMask.test(i))continue;
            switch(r->event) {
                case kLocalSmartEventUpdate:smartTimedAction(n,i,*r,r->p3,r->p4,0,players,silenced,stunned);break;
                case kLocalSmartEventUpdateIc:case kLocalSmartEventUpdateOoc:smartTimedAction(n,i,*r,r->p3,r->p4,0,players,silenced,stunned);break;
                case kLocalSmartEventHealthPct:{
                    if(!engaged||!n.maxHealth)break;
                    const uint32_t pct=uint32_t(uint64_t(n.health)*100/n.maxHealth);
                    if(pct>r->p2||pct<r->p1)break;
                    smartTimedAction(n,i,*r,r->p3,r->p4,0,players,silenced,stunned);break;}
                case kLocalSmartEventManaPct:{
                    if(!engaged||!n.npcMaxMana)break;
                    const uint32_t pct=uint32_t(uint64_t(n.npcMana)*100/n.npcMaxMana);
                    if(pct>r->p2||pct<r->p1)break;
                    smartTimedAction(n,i,*r,r->p3,r->p4,0,players,silenced,stunned);break;}
                case kLocalSmartEventTargetHealthPct:{
                    if(!engaged||!victim||!victim->maxHealth)break;
                    const uint32_t pct=uint32_t(uint64_t(victim->health)*100/victim->maxHealth);
                    if(pct>r->p2||pct<r->p1)break;
                    smartTimedAction(n,i,*r,r->p3,r->p4,victim->guid,players,silenced,stunned);break;}
                case kLocalSmartEventTargetManaPct:{
                    // The victim's mana percentage (a character whose resource is mana).
                    if(!engaged||!victim||victim->resourceType!=LocalResourceType::Mana||!victim->maxMana)break;
                    const uint32_t pct=uint32_t(uint64_t(victim->mana)*100/victim->maxMana);
                    if(pct>r->p2||pct<r->p1)break;
                    smartTimedAction(n,i,*r,r->p3,r->p4,victim->guid,players,silenced,stunned);break;}
                case kLocalSmartEventRange:{
                    if(!engaged||!victim)break;
                    if(npcInRange(n,*victim,float(r->p5),float(r->p6)))smartTimedAction(n,i,*r,r->p3,r->p4,victim->guid,players,silenced,stunned);
                    else timer=1200;
                    break;}
                case kLocalSmartEventIsInMeleeRange:{
                    // Unit::IsWithinMeleeRange(victim, dist): dist + GetMeleeRange (both combat reaches + 4/3, at
                    // least NOMINAL_MELEE_RANGE 5); invert asks for the victim outside it.
                    if(!engaged||!victim)break;
                    const float reach=std::max(localCreatureCombatReach(content->npc(n.entry))+kLocalDefaultCombatReach+4.f/3.f,5.f)+float(r->p5);
                    if((distance2(*victim,n)<reach*reach)!=(r->p6!=0))smartTimedAction(n,i,*r,r->p3,r->p4,victim->guid,players,silenced,stunned);
                    break;}
                case kLocalSmartEventVictimCasting:{
                    if(!engaged||!victim||!victim->castingSpellId||(r->p3&&victim->castingSpellId!=r->p3))break;
                    smartTimedAction(n,i,*r,r->p1,r->p2,victim->guid,players,silenced,stunned);break;}
                case kLocalSmartEventAreaCasting:case kLocalSmartEventAreaRange:{
                    if(!engaged)break;
                    LocalRealmPlayer* found=nullptr;
                    for(const auto& e:n.threat)if(e.guid)if(auto* p=player(e.guid,players)) {
                        if(p->dead||!p->health)continue;
                        if(r->event==kLocalSmartEventAreaCasting&&!p->castingSpellId)continue;
                        if(!npcInRange(n,*p,float(r->p5),float(r->p6)))continue;
                        found=p;break;
                    }
                    if(found){if(!smartConditionsHold(n,*r,found->guid,players)){timer=5000;break;}smartProcessEvent(n,i,*r,found->guid,players,silenced,stunned);timer=smartRoll(r->p3,r->p4);}
                    else timer=r->event==kLocalSmartEventAreaRange?1200:smartRoll(r->p3,r->p4);
                    break;}
                case kLocalSmartEventFriendlyHealth:{
                    if(!engaged)break;
                    // DoSelectLowestHpFriendly(radius, hpDeficit): the friendly creature
                    // in combat with the largest missing health above the deficit.
                    LocalRealmNpc* best=nullptr;uint32_t bestDeficit=r->p1;
                    for(auto& m:npcs)if(npcFriendlyCandidate(n,m,float(r->p2))&&m.targetGuid){const uint32_t deficit=m.maxHealth>m.health?m.maxHealth-m.health:0;if(deficit>bestDeficit||(deficit==bestDeficit&&deficit&&!best)){best=&m;bestDeficit=deficit;}}
                    if(!best){timer=smartRoll(1000,3000);break;}
                    smartTimedAction(n,i,*r,r->p3,r->p4,best->guid,players,silenced,stunned);break;}
                case kLocalSmartEventFriendlyHealthPct:{
                    if(!engaged)break;
                    LocalRealmNpc* found=nullptr;uint64_t foundPlayer=0;
                    if(r->target==kLocalSmartTargetSelf||r->target==kLocalSmartTargetInvoker) {
                        // DoSelectLowestHpPercentFriendly(radius, 0, hpPct).
                        uint32_t bestPct=r->p5+1;
                        for(auto& m:npcs)if(npcFriendlyCandidate(n,m,float(r->p6),true)){const uint32_t pct=m.maxHealth?uint32_t(uint64_t(m.health)*100/m.maxHealth):100;if(pct<bestPct){bestPct=pct;found=&m;}}
                    } else for(const auto& t:smartTargets(n,*r,n.smartInvoker,players)) {
                        // P14 a character of the list too (CLOSEST_PLAYER, PLAYER_RANGE, PLAYER_DISTANCE): IsFriendlyTo, alive, IsInCombat.
                        if(t.p&&!t.p->dead&&t.p->health&&!npcCanAttack(*t.p,n)&&combatActive(*t.p)) {
                            const uint32_t pct=t.p->maxHealth?uint32_t(uint64_t(t.p->health)*100/t.p->maxHealth):100;
                            if(pct<=r->p5){foundPlayer=t.p->guid;break;}
                            continue;
                        }
                        if(!(t.m&&!t.m->dead&&t.m->targetGuid&&npcFriendly(n,*t.m)))continue;
                        const uint32_t pct=t.m->maxHealth?uint32_t(uint64_t(t.m->health)*100/t.m->maxHealth):100;
                        if(pct<=r->p5){found=t.m;break;}
                    }
                    if(!found&&!foundPlayer)break;
                    smartTimedAction(n,i,*r,r->p3,r->p4,found?found->guid:foundPlayer,players,silenced,stunned);break;}
                case kLocalSmartEventFriendlyMissingBuff:{
                    // spell, radius, repeatMin, repeatMax, onlyInCombat:
                    // DoFindFriendlyMissingBuff - a living friendly creature in
                    // combat (the creature itself included) without the aura;
                    // one of them at random is the invoker.
                    if(r->p5&&!engaged)break;
                    std::vector<LocalRealmNpc*> found;
                    for(auto& m:npcs)if(npcFriendlyCandidate(n,m,float(r->p2),true)&&m.targetGuid&&!npcBuffPresent(m,r->p1))found.push_back(&m);
                    if(found.empty())break;
                    smartTimedAction(n,i,*r,r->p3,r->p4,found[meleeRoll(uint32_t(found.size()-1))]->guid,players,silenced,stunned);break;}
                case kLocalSmartEventFriendlyIsCc:{
                    // radius, repeatMin, repeatMax: DoFindFriendlyCC - a living
                    // friendly creature in combat within the radius under a stun,
                    // fear, confusion or root (FriendlyCCedInRange); one of them
                    // at random is the invoker; none re-arms 1-3 s.
                    if(!engaged)break;
                    std::vector<LocalRealmNpc*> found;
                    for(auto& m:npcs)if(npcFriendlyCandidate(n,m,float(r->p1),true)&&m.targetGuid&&npcCrowdControlled(m))found.push_back(&m);
                    if(found.empty()){timer=smartRoll(1000,3000);break;}
                    smartTimedAction(n,i,*r,r->p2,r->p3,found[meleeRoll(uint32_t(found.size()-1))]->guid,players,silenced,stunned);break;}
                case kLocalSmartEventDistanceCreature:{
                    // guid, entry, distance, repeat: a spawn or the first creature
                    // of the entry within the distance (no invoker).
                    bool near=false;
                    for(const auto& m:npcs) {
                        if(&m==&n||m.dead||m.npcUnsummoned||m.mapId!=n.mapId||m.instanceId!=n.instanceId)continue;
                        if(r->p1){if(m.spawnId!=r->p1||m.npcSummonType)continue;}
                        else if(m.entry!=r->p2)continue;
                        if(distance2(n.x,n.y,n.z,m.x,m.y,m.z)<=float(r->p3)*float(r->p3)){near=true;break;}
                    }
                    if(!near){timer=r->p4;break;}
                    smartTimedAction(n,i,*r,r->p4,r->p4,0,players,silenced,stunned);break;}
                case kLocalSmartEventDistanceGameObject:{
                    // P15 SMART_EVENT_DISTANCE_GAMEOBJECT (guid, entry, distance, repeat): the object of that spawn guid within the
                    // distance (FindGameObjectNear, then IsInRange) - the creature's instance object, or in the open world the
                    // catalog's placed object of that guid present now (an unplaced one is not found) - else any object of the
                    // entry within it (GetGameObjectListWithEntryInGrid). No invoker; RecalcTimer(repeat) either way.
                    const float reach=float(r->p3);bool near=false;
                    const auto present=[&](const LocalGameObject& o){return !(o.eventId&&!std::binary_search(activeWorldEvents.begin(),activeWorldEvents.end(),o.eventId))&&!worldObjectDespawned(o.id);};
                    const auto inReach=[&](const LocalGameObject& o){return distance2(n.x,n.y,n.z,o.x,o.y,o.z)<=reach*reach;};
                    if(content&&r->p1) {
                        if(n.instanceId){if(const auto* o=content->gameObject(kLocalInstanceObjectIdBit|r->p1);o&&o->instanceObject&&o->mapId==n.mapId&&!o->worldObject)near=inReach(*o);}
                        else if(const auto* o=content->gameObject(kLocalQuestObjectIdBit|r->p1);o&&!o->instanceObject&&o->mapId==n.mapId&&present(*o))near=inReach(*o);
                    } else if(content&&r->p2) {
                        for(const auto* o:content->instanceObjectsNear(n.mapId,n.x,n.y,reach))
                            if(!n.instanceId==o->worldObject&&o->entry==r->p2&&localNpcSharesObjectPhase(n,*o)&&inReach(*o)){near=true;break;}
                        if(!near&&!n.instanceId)for(const auto* o:content->questObjectsNear(n.mapId,n.x,n.y,reach))
                            if(o->entry==r->p2&&inReach(*o)&&present(*o)){near=true;break;}
                    }
                    if(!near){timer=r->p4;break;}
                    smartTimedAction(n,i,*r,r->p4,r->p4,0,players,silenced,stunned);break;}
                case kLocalSmartEventHasAura:{
                    const uint32_t count=npcAuraCount(n,r->p1);
                    if((!r->p2&&!count)||(r->p2&&count>=r->p2))smartTimedAction(n,i,*r,r->p3,r->p4,0,players,silenced,stunned);
                    break;}
                case kLocalSmartEventTargetBuffed:{
                    // spell, count: the victim's GetAuraCount(spell) >= count.
                    if(!victim)break;
                    uint32_t count=0;
                    for(const auto& a:npcPeriodic)if(a.target==victim->guid&&a.spell==r->p1&&a.remaining)count+=std::max<uint8_t>(1,a.stacks);
                    for(const auto& a:victim->statAuras)if(a.spellId==r->p1&&a.remainingMs)count+=std::max<uint8_t>(1,a.stacks);
                    if(count<r->p2)break;
                    smartTimedAction(n,i,*r,r->p3,r->p4,victim->guid,players,silenced,stunned);break;}
                case kLocalSmartEventIsBehindTarget:{
                    // min, max (initial), repeatMin, repeatMax, rangeMin, rangeMax:
                    // the creature stands outside the victim's front half-circle
                    // within the range (a rangeMax of 0 never fires).
                    if(!victim||!r->p6){timer=smartRoll(r->p1,r->p2);break;}
                    if(npcInRange(n,*victim,float(r->p5),float(r->p6))) {
                        float angle=std::atan2(n.y-victim->y,n.x-victim->x)-victim->orientation;
                        while(angle>3.14159265f)angle-=6.2831853f;while(angle<-3.14159265f)angle+=6.2831853f;
                        if(std::fabs(angle)>3.14159265f/2){smartTimedAction(n,i,*r,r->p3,r->p4,victim->guid,players,silenced,stunned);break;}
                    }
                    timer=smartRoll(r->p1,r->p2);break;}
                case kLocalSmartEventNearPlayers:case kLocalSmartEventNearPlayersNegation:{
                    // minCount (maxCount), radius, firstTimer, repeatMin, repeatMax:
                    // the players within the radius counted.
                    uint32_t count=0;
                    for(const auto* p:players)if(p&&p->mapId==n.mapId&&p->instanceId==n.instanceId&&distance2(*p,n)<=float(r->p2)*float(r->p2))++count;
                    const bool fire=r->event==kLocalSmartEventNearPlayers?count>=r->p1:count<r->p1;
                    if(fire&&!smartConditionsHold(n,*r,0,players)){timer=5000;break;}
                    if(fire)smartProcessEvent(n,i,*r,0,players,silenced,stunned);
                    timer=smartRoll(r->p4,r->p5);break;}
                case kLocalSmartEventNearUnit:case kLocalSmartEventNearUnitNegation:{
                    // type (0 creature, 1 object), entry, count, range, timer: the
                    // creatures (the owner among them) or summoned objects of the entry within the range.
                    uint32_t count=0;const float range2=float(r->p4)*float(r->p4);
                    if(r->p1){for(const auto& o:transientObjects)if(o.entry==r->p2&&o.mapId==n.mapId&&o.instanceId==n.instanceId&&distance2(o.x,o.y,o.z,n.x,n.y,n.z)<=range2)++count;}
                    else for(const auto& m:npcs)if(m.entry==r->p2&&m.mapId==n.mapId&&m.instanceId==n.instanceId&&!m.npcDespawned&&!m.npcUnsummoned&&distance2(m.x,m.y,m.z,n.x,n.y,n.z)<=range2)++count;
                    const bool fire=r->event==kLocalSmartEventNearUnit?count>=r->p3:count<r->p3;
                    if(fire&&!smartConditionsHold(n,*r,0,players)){timer=5000;break;}
                    if(fire)smartProcessEvent(n,i,*r,0,players,silenced,stunned);
                    timer=r->p5;break;}
                default:break;
            }
        }
        changed=smartUpdateStoredEvents(n,elapsedMs,players,silenced,stunned)||changed;
        changed=smartUpdateList(n,elapsedMs,players,engaged,silenced,stunned)||changed;
        changed=smartTextTimers(n,elapsedMs,players)||changed;
        smartLineOfSight(n,players,engaged);
        return changed;
    }
    /// The stored timed events (CREATE_TIMED_EVENT): each is an UPDATE row
    /// whose action fires TIMED_EVENT_TRIGGERED(id) at its chance; a repeat
    /// re-arms it, a NOT_REPEATABLE one is removed after firing.
    bool smartUpdateStoredEvents(LocalRealmNpc& n,uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players,bool silenced,bool stunned) {
        if(n.smartTimedEvents.empty())return false;
        (void)silenced;(void)stunned;
        std::vector<uint32_t> fired;
        for(auto& ev:n.smartTimedEvents) {
            ev.timerMs-=std::min(ev.timerMs,elapsedMs);
            if(ev.timerMs)continue;
            if(ev.chance>=100||meleeRoll(99)<ev.chance)fired.push_back(ev.id);
            ev.timerMs=ev.once?0:std::max<uint32_t>(1,smartRoll(ev.repeatMinMs,ev.repeatMaxMs));
        }
        for(const auto id:fired)smartFireEvents(n,kLocalSmartEventTimedEventTriggered,0,players,id);
        std::erase_if(n.smartTimedEvents,[](const auto& ev){return ev.once&&!ev.timerMs;});
        return true;
    }
    bool npcFriendly(const LocalRealmNpc& n,const LocalRealmNpc& m) const {
        const uint32_t a=npcFaction(n),b=npcFaction(m);
        return a&&b&&a==b;
    }
    /// 2.39 SET_INST_DATA: InstanceScript::SetData kept per map instance. No
    /// instance script reads it locally (doors, encounter states are outside
    /// the catalog); it is recorded so a later consumer can.
    std::map<uint64_t,std::map<uint32_t,uint32_t>> instanceData;
    void smartSetInstanceData(const LocalRealmNpc& n,uint32_t field,uint32_t data){smartSetInstanceData(n.mapId,n.instanceId,field,data);}
    /// 3.07: the script's base object's instance (a creature's or an object's).
    void smartSetInstanceData(uint32_t mapId,uint32_t instanceId,uint32_t field,uint32_t data) {
        if(instanceId&&mapId==109u&&field==10u) {
            instancePortSetData(mapId,instanceId,field,data);
            LOG_DEBUG("[LOCAL_INSTANCE_PORT] map=109 instance=",instanceId," type=",field," data=",data);
            return;
        }
        // P14 f7 instance_serpentshrine_cavern SetData: DATA_PLATFORM_KEEPER_RESPAWNED (20) adds a keeper up to MAX_KEEPER_COUNT 54,
        // DATA_PLATFORM_KEEPER_DIED (21) removes one down to MIN_KEEPER_COUNT 0 - GetData(DATA_ALIVE_KEEPERS 22) reads the count.
        if(instanceId&&mapId==548u&&(field==20u||field==21u)) {
            auto& keepers=instanceData[(uint64_t(mapId)<<32)|instanceId][22u];
            if(field==20u&&keepers<54u)++keepers;else if(field==21u&&keepers>0u)--keepers;
            LOG_DEBUG("[LOCAL_INSTANCE_PORT] map=548 instance=",instanceId," alive keepers=",keepers);
            return;
        }
        // a tracked type (its GetData returns what SetData stored) is
        // kept with the instance and saved; the rest stays an inert record.
        // a persistent-only type is no SetData's to change.
        if(const auto* tracked=instanceId?localInstanceDataType(mapId,field):nullptr;tracked&&!tracked->persistentOnly)
            for(auto& inst:instances)if(inst.id==instanceId&&inst.mapId==mapId) {
                auto it=std::lower_bound(inst.data.begin(),inst.data.end(),std::make_pair(field,0u),[](const auto& a,const auto& b){return a.first<b.first;});
                const bool kept=it!=inst.data.end()&&it->first==field;
                // a counter type: `++M` - one more than GetData returned.
                if(tracked->counter)data=(kept?it->second:tracked->initial)+1;
                if(kept)it->second=data;
                else if(inst.data.size()<kLocalMaxInstanceDataValues)inst.data.insert(it,{field,data});
                LOG_INFO("[LOCAL_INSTANCE_DATA] map=",mapId," instance=",instanceId," type=",field," data=",data," pending_save=1");
                instancePortSetData(mapId,instanceId,field,data); // 3.05 the ported SetData's side effects
                return;
            }
        auto& fields=instanceData[(uint64_t(mapId)<<32)|instanceId];
        if(fields.size()>=256&&!fields.count(field))return;
        fields[field]=data;
        LOG_DEBUG("[LOCAL_SMART] instance data map=",mapId," instance=",instanceId," field=",field," data=",data);
        instancePortSetData(mapId,instanceId,field,data); // 3.05
    }
    /// 3.26 InstanceScript::StorePersistentData for a persistent-only type of
    /// the table: kept with the instance and saved, no SetData side effects.
    void instanceStorePersistentData(uint32_t mapId,uint32_t instanceId,uint32_t index,uint32_t data) {
        const auto* tracked=instanceId?localInstanceDataType(mapId,index):nullptr;
        if(!tracked||!tracked->persistentOnly)return;
        for(auto& inst:instances)if(inst.id==instanceId&&inst.mapId==mapId) {
            auto it=std::lower_bound(inst.data.begin(),inst.data.end(),std::make_pair(index,0u),[](const auto& a,const auto& b){return a.first<b.first;});
            if(it!=inst.data.end()&&it->first==index)it->second=data;
            else if(inst.data.size()<kLocalMaxInstanceDataValues)inst.data.insert(it,{index,data});
            LOG_INFO("[LOCAL_INSTANCE_DATA] map=",mapId," instance=",instanceId," persistent=",index," data=",data," pending_save=1");
            return;
        }
    }
    /// FriendlyCCedInRange's crowd-control test on the creature controls the
    /// authority tracks: a stun (Unit::SetStunned) or a full root (a snare of
    /// 99 % or more - the reference's isFrozen / UNIT_STATE_ROOT).
    bool npcCrowdControlled(const LocalRealmNpc& m) const {
        if(localNpcStunned(m))return true;
        for(const auto& a:m.snares)if(a.remainingMs&&a.percent>=99)return true;
        return false;
    }
    /// P14 a vehicle caster's allies include the vehicles (itself too): a driven Wyrmrest drake's Life Burst 57143 heals the other
    /// drakes around it (WorldObjectSpellAreaTargetCheck has no vehicle rule); other casters still pass the vehicles by.
    bool npcFriendlyCandidate(const LocalRealmNpc& n,const LocalRealmNpc& m,float radius,bool includeSelf=true) const {
        if((&m==&n&&!includeSelf)||m.dead||!m.health||m.npcDespawned||m.mapId!=n.mapId||m.instanceId!=n.instanceId||m.scriptActorId||m.transportEntry||(m.vehicleId&&!n.vehicleId))return false;
        if(&m!=&n&&!npcFriendly(n,m))return false;
        return distance2(n.x,n.y,n.z,m.x,m.y,m.z)<=radius*radius;
    }
    /// The running timed action list (SmartScript::OnUpdate's mTimedActionList
    /// loop): only the enabled row's timer runs, paused by the list's timer
    /// type; when it fires the next row is enabled.
    bool smartUpdateList(LocalRealmNpc& n,uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players,bool engaged,bool silenced,bool stunned) {
        if(!n.smartListId)return false;
        const auto list=localNpcSmartList(n.smartListId);
        const size_t count=size_t(list.second-list.first);
        if(n.smartListIndex>=count){n.smartListId=0;return true;}
        if(n.smartListTimerType==0&&engaged)return false;
        if(n.smartListTimerType==1&&!engaged)return false;
        const auto& r=list.first[n.smartListIndex];
        // SmartScript::UpdateTimer: a list row outside the creature's event phase neither counts down nor fires.
        if(!smartInPhase(n,r.phaseMask))return true;
        n.smartListTimer-=std::min(n.smartListTimer,elapsedMs);
        if(n.smartListTimer)return true;
        const bool castingBar=n.npcCastingSpellId&&(!n.npcSpellLaunched||n.npcChanneling);
        if(r.casts()&&castingBar&&!(r.castFlags()&kLocalSmartCastInterruptPrevious)){n.smartListTimer=1200;return true;}
        if(r.casts()&&n.npcCastingSpellId&&n.npcSpellLaunched&&!n.npcChanneling&&!(r.castFlags()&kLocalSmartCastTriggered))return true;
        // 2.41: a list row's conditions (ProcessTimedAction: 5 s until the next try).
        if(!smartConditionsHold(n,r,n.smartInvoker,players)){n.smartListTimer=5000;return true;}
        smartProcessAction(n,0,r,0,players,silenced,stunned,true);
        ++n.smartListIndex;
        if(n.smartListIndex>=count)n.smartListId=0;
        else n.smartListTimer=smartRoll(list.first[n.smartListIndex].p1,list.first[n.smartListIndex].p2);
        return true;
    }
    // P20 a script's hold of a creature movement flag (SmartAI SET_FLY / SET_SWIM / SET_HOVER): what Unit::SetCanFly /
    // SetDisableGravity / Creature::SetSwim / Unit::SetHover put into its MovementInfo until the next
    // Creature::UpdateMovementFlags (npcScriptMoveRelocated).
    void npcHoldScriptMove(LocalRealmNpc& n,uint32_t flag,bool on) {
        n.npcScriptMoveMask|=flag;
        if(on)n.npcScriptMoveFlags|=flag;else n.npcScriptMoveFlags&=~flag;
    }
    /// P20 Creature::UpdateMovementFlags at a relocation of the creature (Map::CreatureRelocation -> UpdatePositionData ->
    /// Unit::ProcessTerrainStatusUpdate) or its respawn, over a script's held flags: not while a character moves it
    /// (m_movedByPlayer: a possession or a driven vehicle). With flight allowed and in the air it sets CAN_FLY (Flight
    /// CanFly) or DISABLE_GRAVITY and clears HOVER (no hover aura); otherwise it clears CAN_FLY and DISABLE_GRAVITY and sets
    /// HOVER for a Hover template; Swim always follows the liquid. So a held flag the template view
    /// (npcMovementView) would set anyway, or one it clears, goes; a set CAN_FLY / DISABLE_GRAVITY survives in the air and a
    /// set HOVER on the ground, as nothing there clears them.
    void npcScriptMoveRelocated(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
        if(!n.npcScriptMoveMask||n.npcPossessedBy)return;
        for(const auto* p:players)if(p&&p->vehicleGuid==n.guid&&p->vehicleControl)return;
        const auto mobility=localCreatureMobilityTemplate(n.entry);
        const float floor=groundZOr(n.mapId,n.x,n.y,n.z,n.z);
        const bool flightBranch=mobility.flight&&(n.z>floor+0.05f||n.z<floor-0.05f);
        const uint32_t keep=localScriptMoveAfterRelocation(n.npcScriptMoveFlags&n.npcScriptMoveMask,flightBranch);
        n.npcScriptMoveMask=keep;n.npcScriptMoveFlags=keep;
    }
    // ------------------------------------------------------------- cast machine
    /// P20 Spell::SendInterrupted: a creature's cast cancelled before it finished - Spell::cancel of a cast still preparing,
    /// a missile in flight (SPELL_STATE_DELAYED) or a channel cancelled by another (Unit::InterruptSpell: an interrupt, a
    /// silence, a stun, a death, a possession), and Spell::_cast refusing it when the bar ends (CheckCast, no power, no
    /// target: SendCastResult then SendInterrupted(0)) - tells every client in range, SMSG_SPELL_FAILURE and
    /// SMSG_SPELL_FAILED_OTHER. A cast that completes, a channel that runs out and a channel whose target is lost
    /// (UpdateChanneledTargetList: finish, not cancel) do not.
    void npcCastInterrupted(LocalRealmNpc& n) {
        if(!n.npcCastingSpellId)return;
        n.npcCastFailSpell=n.npcCastingSpellId;++n.npcCastFailSerial;
    }
    void npcCancelChannelOrCast(LocalRealmNpc& n,bool interrupted=true) {
        if(interrupted)npcCastInterrupted(n);
        if(n.npcChanneling)std::erase_if(npcPeriodic,[&](const auto& a){const bool gone=a.caster==n.guid&&a.spell==n.npcCastingSpellId;if(gone){npcControlEnded(a,nullptr);npcAuraRemoved(a);}return gone;});
        // 2.41: a channelled aura on the creature itself (or a creature target)
        // ends with the channel (Aura::Update on a channeled spell).
        if(n.npcChanneling){const uint32_t spell=n.npcCastingSpellId;const uint64_t caster=n.guid;
            const auto ended=[&](const LocalNpcBuff& b){return b.spellId==spell&&b.casterGuid==caster;};
            npcEraseBuffs(n,ended);if(auto* m=npc(n.npcCastTargetGuid);m&&m!=&n)npcEraseBuffs(*m,ended);
            // Spell::cancel: RemoveDynObject - the channel's ground aura
            // object goes with it (the next ground tick takes its auras off).
            for(auto& gnd:npcGroundEffects)if(gnd.caster==caster&&gnd.spellId==spell)gnd.remainingMs=0;}
        n.npcChanneling=false;n.npcChannelRemainingMs=0;
        localCancelNpcSpellCast(n);
    }
    /// Spell::cast for the prepared creature spell: the cost is paid, the hit
    /// result of a single-target spell is rolled here (a missile carries it),
    /// then the effects land now or at the end of the flight.
    void npcSpellLaunch(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
        const auto* spell=content->spell(n.npcCastingSpellId);
        if(!spell){localCancelNpcSpellCast(n);return;}
        // TARGET_UNIT_NEARBY_ENEMY: Spell::_cast selects the nearest enemy
        // before it takes the power; none fails the cast (BAD_IMPLICIT_TARGETS).
        if(spell->npcNearbyEnemy) {
            const auto* nearest=npcNearestEnemyPlayer(n,*spell,players);
            if(!nearest){LOG_INFO("[LOCAL_NPC_SPELL] cancel npc=",n.guid," spell=",spell->id," reason=no-nearby-enemy");npcCastInterrupted(n);localCancelNpcSpellCast(n);return;}
            n.npcCastTargetGuid=nearest->guid;
        }
        // TARGET_DEST_NEARBY_ENTRY: the same search for the named creature;
        // none fails the cast as well.
        if(spell->npcSummonDest==kLocalNpcDestNearbyEntry) {
            float x,y,z,o;
            if(!npcNearbyEntryDest(n,*spell,x,y,z,o)){LOG_INFO("[LOCAL_NPC_SPELL] cancel npc=",n.guid," spell=",spell->id," reason=no-nearby-entry");npcCastInterrupted(n);localCancelNpcSpellCast(n);return;}
        }
        // Spell::CheckCast: an effect at TARGET_UNIT_PET without a guardian pet (or charm) fails the cast
        // (SPELL_FAILED_NO_PET). NOT kept: AzerothCore refuses it at the cast's start; here the cast time has run.
        if(localNpcEntryHitNeedsPet(spell->id)&&!npcGuardianPetOf(n)){LOG_INFO("[LOCAL_NPC_SPELL] cancel npc=",n.guid," spell=",spell->id," reason=no-pet");npcCastInterrupted(n);localCancelNpcSpellCast(n);return;}
        if(n.npcCastManaCost) {
            if(!npcCanPay(n,*spell,n.npcCastManaCost)){LOG_INFO("[LOCAL_NPC_SPELL] cancel npc=",n.guid," spell=",spell->id," reason=no-power");npcCastInterrupted(n);localCancelNpcSpellCast(n);return;}
            npcPay(n,*spell,n.npcCastManaCost);n.npcCastManaCost=0;
        }
        auto* recipient=player(n.npcCastTargetGuid,players);
        const bool single=spell->npcTargetShape==0&&!spell->npcChainTargets&&recipient;
        // Spell::SelectExplicitTargets -> Unit::GetMagicHitRedirectTarget:
        // a hostile MAGIC spell at its explicit enemy goes to the Grounding
        // Totem whose SPELL_MAGNET that character holds; the charge goes with
        // it and KillMagnetEvent kills the totem as the spell arrives.
        if(single&&spell->sourceDamageClass==1&&!spell->npcPositive&&!spell->npcUtility&&!spell->npcNoRedirect&&!npcTrigger(n)&&!spell->npcChannel)
            if(auto* magnet=totemMagnetFor(*recipient,n,players)) {
                emitCombatEvent(localNpcSpellPhase(n,*spell,LocalCombatEventKind::SpellCast,magnet->guid),players);
                const uint32_t lost=magnet->health;
                magnet->health=0;magnet->dead=true;magnet->targetGuid=0;
                LocalCombatEvent hit{0,n.guid,magnet->guid,spell->id,magnet->mapId,magnet->instanceId,lost,lost,0,
                    spell->damage?LocalCombatEventKind::SpellDamage:LocalCombatEventKind::SpellHit,true};
                hit.attackType=LocalCombatAttackType::Magic;hit.spellTypeMask=spell->damage?1:4;hit.schoolMask=spell->schoolMask;
                emitCombatEvent(hit,players);
                emitCombatEvent(localDeathProcEvent(magnet->guid,magnet->mapId,magnet->instanceId,false,magnet->level),players);
                emitCombatEvent(localNpcSpellPhase(n,*spell,LocalCombatEventKind::SpellFinish,0),players);
                LOG_INFO("[LOCAL_TOTEM] grounding npc=",n.guid," spell=",spell->id," victim=",recipient->guid," totem=",magnet->guid);
                localCancelNpcSpellCast(n);
                return;
            }
        if(single) {
            const bool magic=spell->sourceDamageClass==1||spell->sourceDamageClass==0;
            n.npcSpellReflected=magic&&spell->damage&&npcSpellReflects(n,*recipient,*spell,players);
            n.npcSpellMissed=spell->sourceDamageClass==1&&!n.npcSpellReflected&&npcSpellMisses(n,*recipient,*spell);
            n.npcSpellResisted=n.npcSpellMissed&&npcMissOutcome==LocalMeleeOutcome::Resist; // 3.51
            n.npcSpellDeflected=n.npcSpellMissed&&npcMissOutcome==LocalMeleeOutcome::Deflect; // 4.54
            n.npcSpellMeleeOutcome=magic?0:uint8_t(uint8_t(npcRollMeleeSpell(n,*recipient,*spell))+1);
        } else {n.npcSpellReflected=false;n.npcSpellMissed=false;n.npcSpellResisted=false;n.npcSpellMeleeOutcome=0;}
        emitCombatEvent(localNpcSpellPhase(n,*spell,LocalCombatEventKind::SpellCast,n.npcCastTargetGuid),players);
        if(single&&spell->sourceProjectileSpeed>0&&std::isfinite(spell->sourceProjectileSpeed)&&!spell->npcChannel) {
            // Source delayed spell flight time is fixed at launch; moving beyond
            // cast range does not cancel a missile.
            const auto distance=std::max(5.f,std::sqrt(distance2(*recipient,n)));
            n.npcCastRemainingMs=uint32_t(std::clamp(distance/spell->sourceProjectileSpeed*1000.f,1.f,60000.f));
            n.npcSpellReturnMs=n.npcSpellReflected?n.npcCastRemainingMs/2:0;
            n.npcSpellLaunched=true;
        } else {
            if(n.npcSpellReflected&&recipient)npcSpellReflectEvent(n,*recipient,*spell,players);
            // P14 a death cast lands at once (npcDeadCasterCast).
            const bool savedDead=npcDeadCasterCast;npcDeadCasterCast=n.dead;
            npcSpellImpactAll(n,players);
            npcDeadCasterCast=savedDead;
        }
    }
    /// The impact of the prepared creature spell on every recipient its shape
    /// selects (Spell::SelectSpellTargets + DoAllEffectOnTarget), then the
    /// triggered spell, then a channel is opened or the cast ends.
    void npcSpellImpactAll(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players,unsigned depth=0) {
        const auto* spell=content->spell(n.npcCastingSpellId);
        if(!spell){localCancelNpcSpellCast(n);return;}
        const bool reflected=n.npcSpellReflected,missed=n.npcSpellMissed,resisted=n.npcSpellResisted,deflected=n.npcSpellDeflected;
        const uint8_t launchedMelee=n.npcSpellMeleeOutcome;
        const auto primaryGuid=n.npcCastTargetGuid;
        const auto spellId=spell->id;
        const bool channel=spell->npcChannel;
        const bool takesCombo=n.npcCastTakesCombo;n.npcCastTakesCombo=false;
        localCancelNpcSpellCast(n);
        npcMissOutcome=resisted?LocalMeleeOutcome::Resist:deflected?LocalMeleeOutcome::Deflect:LocalMeleeOutcome::Miss; // 3.51 the roll launched with it
        LocalMeleeOutcome outcome=npcSpellEffects(n,*spell,primaryGuid,players,reflected,missed,launchedMelee,depth);
        // Spell::_handle_finish_phase: a finishing move takes the creature's
        // combo points once its targets are processed - not when its main target
        // missed, dodged, parried or was immune (DoAllEffectOnTarget keeps
        // m_needComboPoints false then).
        if(takesCombo&&outcome!=LocalMeleeOutcome::Miss&&outcome!=LocalMeleeOutcome::Dodge&&outcome!=LocalMeleeOutcome::Parry&&
           outcome!=LocalMeleeOutcome::Immune&&outcome!=LocalMeleeOutcome::Resist)npcClearComboPoints(n);
        emitCombatEvent(localNpcSpellPhase(n,*spell,LocalCombatEventKind::SpellFinish,0,
            outcome==LocalMeleeOutcome::Critical?LocalMeleeOutcome::Critical:LocalMeleeOutcome::Hit),players);
        LOG_INFO("[LOCAL_NPC_SPELL] impact npc=",n.guid," entry=",n.entry," spell=",spellId," target=",primaryGuid," outcome=",int(outcome));
        if(channel&&outcome==LocalMeleeOutcome::Hit&&!n.dead&&depth==0) {
            // The channel holds the creature for the aura's duration (2.41: a
            // permanent channel until death, evade, a stun or an interrupt).
            n.npcCastingSpellId=spellId;n.npcCastTargetGuid=primaryGuid;n.npcChanneling=true;n.npcChannelRemainingMs=spell->npcChannelPermanent?UINT32_MAX:spell->durationMs;
            n.npcSpellLaunched=true;n.npcCastRemainingMs=0;
        }
    }
    /// One recipient's share of a creature spell (all effects, one hit roll).
    /// 4.1089 spell_lich_king_vo_blocker: the aura's first application (a refresh runs no
    /// AURA_EFFECT_HANDLE_REAL apply) casts a random whisper 58208-58223 at the character -
    /// the caster whispers its broadcast text, PlayDistanceSound plays its sound to the character.
    std::map<uint64_t,uint64_t> lichKingVoUntil; // character -> the blocker aura's end (authority clock)
    void lichKingVoBlocker(const LocalRealmNpc& n,const LocalSpellDefinition& d,const LocalRealmPlayer& p) {
        auto& until=lichKingVoUntil[p.guid];
        const bool held=until>authorityClockMs;
        until=authorityClockMs+std::max<uint32_t>(d.durationMs,1u);
        if(held)return;
        const auto& w=kLocalLichKingWhispers[smartRoll(0,uint32_t(std::size(kLocalLichKingWhispers)-1))];
        std::string text=w.text;
        for(size_t at=text.find("$n");at!=std::string::npos;at=text.find("$n",at+p.name.size()))text.replace(at,2,p.name);
        appendNpcDialogue(n.guid,p,p.mapId,p.instanceId,std::move(text),kLocalChatMonsterWhisper,w.sound);
        LOG_INFO("[LOCAL_NPC_SPELL] lich king whisper npc=",n.guid," player=",p.guid," spell=",w.spell);
    }
    LocalMeleeOutcome npcSpellEffectsOn(LocalRealmNpc& n,const LocalSpellDefinition& d,LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players,
                                       bool reflected,bool missed,uint8_t launchedMelee,float damageMultiplier) {
        LocalMeleeOutcome outcome;
        // Unit::IsImmunedToSpell: a character with a SCHOOL_IMMUNITY view
        // of the spell's school takes nothing of a harmful spell (SPELL_MISS_IMMUNE).
        // P14 a creature aura the character holds whose negative SPELL_LINK_AURA names this spell (Aura::HandleAuraSpecificMods'
        // ApplySpellImmune IMMUNITY_ID): SPELL_MISS_IMMUNE - Worgen's Call 53095 keeps Infected Worgen Bite 53094 off.
        const bool linkedImmune=!d.sourceNoImmunities&&std::any_of(p.harmfulAuras.begin(),p.harmfulAuras.end(),[&](const auto& h){
            if(!h.spellId)return false;const auto ids=localSpellLinkedImmunities(h.spellId);return std::find(ids.begin(),ids.end(),d.id)!=ids.end();});
        if(!reflected&&!d.npcUtility&&(linkedImmune||playerImmuneToSchool(p,d.schoolMask)||
           (d.id==33786&&localAntiMagicAuraImmunity(p,*content,d)))) {
            LocalCombatEvent hit{0,n.guid,p.guid,d.id,n.mapId,n.instanceId,0,0,0,LocalCombatEventKind::SpellHit};
            hit.attackType=LocalCombatAttackType::Magic;hit.spellTypeMask=4;hit.outcome=LocalMeleeOutcome::Immune;
            emitCombatEvent(hit,players);
            return LocalMeleeOutcome::Immune;
        }
        // spell_q12611_deathbolt (Thalgran Blightbringer's Deathbolt 51854): a character holding Freya's Ward 51845 (its channel)
        // casts Sevenfold Retribution 51856 at him, triggered; else he casts Deathbolt 51855 at her (9500-10500 physical), triggered.
        if(d.id==kLocalThalgranDeathbolt&&!reflected&&!p.dead) {
            const bool warded=std::any_of(p.statAuras.begin(),p.statAuras.end(),[](const LocalStatAura& a){return a.spellId==kLocalFreyasWard&&a.remainingMs;})||
                (p.castChanneling&&p.castingSpellId==kLocalFreyasWard);
            if(warded){if(pendingTriggeredCasts.size()<64)pendingTriggeredCasts.push_back({p.guid,n.guid,kLocalSevenfoldRetribution});}
            else npcAuraDamage(n,p,kLocalDeathboltDamage,1,smartRoll(9500,10500),players,false);
            LOG_INFO("[LOCAL_NPC_SPELL] deathbolt npc=",n.guid," player=",p.guid," warded=",warded?1:0);
            return LocalMeleeOutcome::Hit;
        }
        // Spell::DoSpellHitOnUnit: a hostile caster's spell hit removes the victim's AURA_INTERRUPT_FLAG_HITBYSPELL auras -
        // the Noblegarden Bunny 61734 the character holds.
        if(!d.npcUtility&&!reflected&&npcCanAttack(p,n))for(auto& a:p.statAuras)if(a.remainingMs&&a.spellId==kLocalNoblegardenBunnySpell)
            if(const auto* held=content->spell(a.spellId);held&&(held->auraInterruptFlags&kLocalAuraInterruptHitBySpell))a.remainingMs=0;
        const bool weapon=d.npcWeaponEffect||d.npcWeaponPercent;
        // a weapon strike at the explicit target beside the area's knockback (npcVictimWeapon, 32907): the other
        // characters in the area take the knockback alone (npcSpellSideEffects below) - the hit without the strike.
        // P14 likewise the school damage at the explicit target beside the area's knockback / power burn (npcVictimDamage, Wail of
        // Souls 62129).
        if((d.npcVictimWeapon||d.npcVictimDamage)&&npcAuraVictimGuid&&p.guid!=npcAuraVictimGuid) {
            outcome=missed?npcMissOutcome:LocalMeleeOutcome::Hit;
            LocalCombatEvent hit{0,n.guid,p.guid,d.id,n.mapId,n.instanceId,0,0,0,LocalCombatEventKind::SpellHit};
            hit.attackType=LocalCombatAttackType::Magic;hit.spellTypeMask=4;hit.outcome=outcome;
            emitCombatEvent(hit,players);
        }
        else if(d.sourceDamageClass==2||d.sourceDamageClass==3)outcome=npcMeleeSpellImpact(n,p,d,players,launchedMelee,damageMultiplier);
        else if(weapon&&!reflected) {
            // A weapon-damage effect on a NONE / MAGIC class spell (2.37):
            // SpellHitResult decided by the magic roll (a NONE class never
            // misses), then EffectWeaponDmg as spell damage of its school.
            outcome=npcMeleeSpellImpact(n,p,d,players,uint8_t(uint8_t(missed?LocalMeleeOutcome::Miss:LocalMeleeOutcome::Hit)+1),damageMultiplier);
        } else if(!reflected&&!d.damage&&npcSpellUnitAura(d))outcome=npcAuraApply(n,p,d,players,missed);
        else if(!reflected&&!d.damage&&(npcSpellHasExtras(d)||npcSpellSideEffectOnly(d)||(d.npcTriggerSpellId&&!npcSpellUnitAura(d)))) {
            // A spell of direct effects without a damage or aura part (a power
            // burn, a dispel, a kill credit): the hit result alone; a utility
            // spell is positive at the pin and never misses.
            // 2.90: so is a spell that only interrupts, knocks back or pulls
            // (it fell to npcSpellHit before, which refuses a spell without
            // damage, so its side effects never ran).
            // 3.18: and a hostile spell whose only effect is a TRIGGER_SPELL:
            // Spell::DoAllEffectOnTarget reaches every unit it hits, and the
            // trigger fires there (Magic Pull's 50770 at each character).
            outcome=missed&&!d.npcUtility?npcMissOutcome:LocalMeleeOutcome::Hit;
            LocalCombatEvent hit{0,n.guid,p.guid,d.id,n.mapId,n.instanceId,0,0,0,LocalCombatEventKind::SpellHit};
            hit.attackType=LocalCombatAttackType::Magic;hit.spellTypeMask=4;hit.outcome=outcome;
            emitCombatEvent(hit,players);
        } else if(!reflected&&!d.damage) {
            // a spell whose effects at the character are all cosmetic (a
            // dummy without a coded case: Gandling's Shadow Portal 17950):
            // Spell::DoAllEffectOnTarget still rolls the hit and reaches the
            // unit, the caster's SpellHitTarget with it.
            outcome=missed&&!d.npcUtility?npcMissOutcome:LocalMeleeOutcome::Hit;
            LocalCombatEvent hit{0,n.guid,p.guid,d.id,n.mapId,n.instanceId,0,0,0,LocalCombatEventKind::SpellHit};
            hit.attackType=LocalCombatAttackType::Magic;hit.spellTypeMask=4;hit.outcome=outcome;
            emitCombatEvent(hit,players);
        } else {
            outcome=reflected?npcSpellReflectedHit(n,d,players,p.guid):npcSpellHit(n,p,d,players,false,missed,damageMultiplier);
            if(!reflected&&!missed&&outcome!=LocalMeleeOutcome::Miss&&npcSpellUnitAura(d))npcAuraApply(n,p,d,players,false,false);
        }
        // P14 npcVictimDamage: an explicit target beyond the caster's area takes the damage alone - the knockback and the burn
        // reach only the units the area search selected (Spell::SelectImplicitAreaTargets, Spell.cpp:1300).
        const bool victimBeyondArea=d.npcVictimDamage&&p.guid==npcAuraVictimGuid&&!npcVictimDamageInArea(n,d,p);
        if(outcome!=LocalMeleeOutcome::Miss&&outcome!=LocalMeleeOutcome::Immune&&outcome!=LocalMeleeOutcome::Dodge&&outcome!=LocalMeleeOutcome::Parry&&!reflected) {
            if(!p.dead&&!victimBeyondArea)npcSpellSideEffects(n,d,p,players);
            if(!victimBeyondArea)npcSpellExtras(n,d,p,players);
            npcHitLinksOnPlayer(n,d,p,players); // 4.1377
            // Spell::EffectAddComboPoints -> AddComboPointGain, given in the
            // finish phase (Unit::AddComboPoints).
            if(d.npcComboPoints)npcAddComboPoints(n,p.guid,d.npcComboPoints);
            creatureAISpellHitTarget(n,p.guid,d.id,players); // 3.03 Spell::DoAllEffectOnTarget -> SpellHitTarget
        }
        return outcome;
    }
    /// 2.90: the caster's jump lands at its enemy target (EffectJump, or
    /// EffectJumpDest at TARGET_DEST_TARGET_ENEMY); 2.92: a trigger missile at
    /// TARGET_DEST_TARGET_ENEMY needs that enemy as well.
    static bool npcNeedsEnemyTarget(const LocalSpellDefinition& d) {
        return d.npcMovement==kLocalNpcMoveJump||(d.npcMovement==kLocalNpcMoveJumpDest&&(d.npcMovementDest==kLocalNpcDestTarget||localNpcDestTargetRelative(d.npcMovementDest)))||(d.npcDestTriggerSpellId&&!d.npcDestTriggerDest); // 4.1785 a point needs none
    }
    static bool npcSpellSideEffectOnly(const LocalSpellDefinition& d) {
        return d.npcInterrupt||d.npcKnockbackSpeedXY>0||d.npcKnockbackZ.set||d.npcPullSpeedXY>0||d.npcComboPoints; // 3.21 combo points alone
    }
    /// 3.21 Unit::AddComboPoints: up to five points on one target; a new
    /// target starts over (Unit::m_comboTarget / m_comboPoints of the creature).
    static void npcAddComboPoints(LocalRealmNpc& n,uint64_t target,uint8_t count) {
        if(!count||!target)return;
        if(target!=n.npcComboTarget){n.npcComboTarget=target;n.npcComboPoints=std::min<uint8_t>(count,5);}
        else n.npcComboPoints=uint8_t(std::min<uint32_t>(uint32_t(n.npcComboPoints)+count,5));
        LOG_INFO("[LOCAL_NPC_SPELL] combo npc=",n.guid," target=",target," points=",unsigned(n.npcComboPoints));
    }
    /// 3.21 Unit::ClearComboPoints.
    static void npcClearComboPoints(LocalRealmNpc& n){n.npcComboTarget=0;n.npcComboPoints=0;}
    /// 3.21 Spell::CheckCast's combo point check: on the explicit unit target
    /// (Unit::GetComboPoints(target)) for a unit-target spell, else any.
    static bool npcHasComboPointsFor(const LocalRealmNpc& n,const LocalSpellDefinition& d,uint64_t target) {
        if(!n.npcComboPoints)return false;
        return d.npcTargetShape!=0||n.npcComboTarget==target;
    }
    /// 3.21 Unit::ProcDamageAndSpellFor, the attacker's side: a warrior
    /// creature (unit_class 1, Creature::IsClass) whose melee hit its victim
    /// dodged gains a combo point on it and REACTIVE_OVERPOWER (5 s).
    void npcAttackerDodged(LocalRealmNpc& n,uint64_t victim,LocalMeleeOutcome outcome) {
        if(outcome!=LocalMeleeOutcome::Dodge)return;
        const auto* profile=npcStatsProfile(n);if(!profile||profile->unitClass!=1)return;
        npcAddComboPoints(n,victim,1);n.npcOverpowerMs=5000;
    }
    /// 3.21 Unit::UpdateReactives: the end of REACTIVE_OVERPOWER clears the
    /// warrior creature's points; Unit::ClearComboPointHolders at the death or
    /// the departure of the combo target clears them as well.
    void npcComboTick(LocalRealmNpc& n,uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
        if(n.npcOverpowerMs){if(n.npcOverpowerMs<=elapsedMs){n.npcOverpowerMs=0;npcClearComboPoints(n);}else n.npcOverpowerMs-=elapsedMs;}
        if(!n.npcComboTarget)return;
        bool gone=true;
        if(const auto* p=player(n.npcComboTarget,players))gone=p->dead||p->ghost||!p->health||p->mapId!=n.mapId||p->instanceId!=n.instanceId;
        else if(const auto* m=npc(n.npcComboTarget))gone=m->dead||!m->health||m->mapId!=n.mapId||m->instanceId!=n.instanceId;
        if(gone)npcClearComboPoints(n);
    }
    static bool npcSpellHasExtras(const LocalSpellDefinition& d) {
        return d.npcPowerBurn.set||d.npcPowerBurnRage.set||d.npcPowerBurnEnergy.set||d.npcPowerDrain.set||d.npcDispelType||d.npcDispelMechanic||d.npcCharge||d.npcThreatPct||d.npcKillCredit||d.npcCreateItem||
            d.npcSendTaxiPath||d.npcForceCastSpellId||d.npcTeleport||d.npcTeleportSelf||d.npcTeleportFaceCaster||d.npcTeleportCasterDest||d.npcTrickOrTreat||d.npcQuestDisguise||
            d.npcPlayerHealPct||d.npcPlayerEnergize.set||d.npcPlayerEnergizePct||d.npcInstakillPlayer; // P14
    }
    /// A character near-teleported to the spell's spell_target_position row
    /// (the generator keeps the row on the caster's map).
    void npcTeleportPlayerTo(const LocalRealmNpc& n,const LocalSpellDefinition& d,LocalRealmPlayer& p) {
        if(p.dead||p.flight.active)return;
        // P14 Player::TeleportTo another map: a continent's (Map.dbc InstanceType 0, the generator's TELEPORT_CONTINENTS), no
        // instance there - the character's transfer (Teleport Caverns of Time 37778 from Shattrath).
        if(p.mapId!=d.npcTeleportMap) {
            if(d.npcTeleportMap!=0&&d.npcTeleportMap!=1&&d.npcTeleportMap!=530&&d.npcTeleportMap!=571)return;
            p.mapId=d.npcTeleportMap;p.instanceId=0;p.hasInstanceReturn=false;regionTimer=1;
        }
        p.x=d.npcTeleportX;p.y=d.npcTeleportY;p.z=d.npcTeleportZ;p.orientation=d.npcTeleportO;
        p.transportEntry=0;p.portalCooldown=2;++p.positionRevision;finishLocalTeleport(p,*content);
        LOG_INFO("[LOCAL_NPC_SPELL] teleport npc=",n.guid," spell=",d.id," target=",p.guid," map=",p.mapId," x=",p.x," y=",p.y," z=",p.z);
    }
    /// 2.90 Spell::SelectImplicitNearbyTargets for TARGET_UNIT_NEARBY_ENEMY:
    /// the closest attackable character (WorldObjectSpellNearbyTargetCheck:
    /// the distance less its combat reach under the spell's maximum range),
    /// in line of sight; none fails the cast.
    LocalRealmPlayer* npcNearestEnemyPlayer(const LocalRealmNpc& n,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
        LocalRealmPlayer* best=nullptr;float bestDistance=d.range;
        for(auto* p:players) {
            if(!p||p->dead||!p->health||p->mapId!=n.mapId||p->instanceId!=n.instanceId||p->flight.active||!npcCanAttack(*p,n))continue;
            if(playerSeatUnselectable(*p)&&!d.sourceCanTargetUntargetable)continue; // P14 WorldObjectSpellTargetCheck -> _IsValidAttackTarget
            const float distance=std::sqrt(distance2(p->x,p->y,p->z,n.x,n.y,n.z))-kLocalDefaultCombatReach;
            if(distance>=bestDistance)continue;
            if(!d.sourceIgnoreLineOfSight&&!collision.isInLineOfSight(n.mapId,n.x,n.y,n.z+2,p->x,p->y,p->z+2,false))continue;
            best=p;bestDistance=distance;
        }
        return best;
    }
    /// 2.90 Spell::CalculateJumpSpeeds' horizontal speed: the smaller of three
    /// times the base run speed by the effect's ValueMultiplier and the larger
    /// of 28 and four times the current run speed. (A creature's template
    /// speed_run is not modelled locally, as everywhere in its movement.)
    float npcJumpSpeed(const LocalRealmNpc& n,const LocalSpellDefinition& d) const {
        const float speed=std::min(kLocalNpcRunSpeed*n.npcRunSpeedRate*3.f*d.npcJumpMultiplier,std::max(28.f,npcMoveSpeed(n,false)*4.f));
        return std::max(1.f,speed);
    }
    /// 2.90 the caster's own movement effect, once per cast: EffectJump
    /// (MoveJump to the unit target's position), EffectJumpDest (to the
    /// destination: the target's position or a point beside the caster,
    /// MovePositionToFirstCollision), EffectLeap (NearTeleportTo that point),
    /// EffectTeleportUnits on the caster (its spell_target_position row, same
    /// map). A jump is the EFFECT_MOTION_TYPE movement npcMoveJump runs, which
    /// replaces the chase until it lands.
    void npcSpellCasterMovement(LocalRealmNpc& n,const LocalSpellDefinition& d,uint64_t primaryGuid,const std::vector<LocalRealmPlayer*>& players) {
        if(n.dead||!n.health||n.transportEntry||n.vehicleId||n.escortOwner)return;
        const auto* tp=player(primaryGuid,players);const LocalRealmNpc* tn=tp?nullptr:npc(primaryGuid);
        if(tn==&n||(tn&&tn->dead))tn=nullptr;
        if(tp&&(tp->mapId!=n.mapId||tp->instanceId!=n.instanceId))tp=nullptr;
        float x=n.x,y=n.y,z=n.z,o=n.orientation;
        switch(d.npcMovement) {
            case kLocalNpcMoveJump:
                if(!tp&&!tn)return;
                x=tp?tp->x:tn->x;y=tp?tp->y:tn->y;z=tp?tp->z:tn->z;
                npcMoveJump(n,x,y,z,npcJumpSpeed(n,d));break;
            case kLocalNpcMoveJumpDest:
                if(d.npcMovementDest==kLocalNpcDestTarget&&!tp&&!tn)return;
                npcDestPosition(n,d.npcMovementDest,d.npcMovementRadius,tp,tn,x,y,z,o,&d);
                npcMoveJump(n,x,y,z,npcJumpSpeed(n,d));break;
            case kLocalNpcMoveLeap:
                npcDestPosition(n,d.npcMovementDest,d.npcMovementRadius,tp,tn,x,y,z,o,&d);
                n.x=x;n.y=y;n.z=z;break;
            case kLocalNpcMoveTeleport:
                if(n.mapId!=d.npcTeleportMap)return;
                n.x=d.npcTeleportX;n.y=d.npcTeleportY;n.z=d.npcTeleportZ;n.orientation=d.npcTeleportO;break;
            default:return;
        }
        // P14y the unit areas at the spell's destination (npcMovementArea) are centred on the point the jump / leap went to: the
        // selection reads npcAreaPointSet, which npcSpellEffects' guard puts back after the cast.
        if(d.npcMovementArea&&(d.npcMovement==kLocalNpcMoveJumpDest||d.npcMovement==kLocalNpcMoveLeap)){npcAreaPointSet=true;npcAreaPointX=x;npcAreaPointY=y;npcAreaPointZ=z;}
        LOG_INFO("[LOCAL_NPC_SPELL] caster-move npc=",n.guid," spell=",d.id," kind=",unsigned(d.npcMovement)," to=",x,",",y,",",z);
    }
    /// The remaining direct effects of a creature spell that hit a player
    /// (2.37): POWER_BURN, POWER_DRAIN, DISPEL, DISPEL_MECHANIC, CHARGE,
    /// MODIFY_THREAT_PERCENT, KILL_CREDIT2 and CREATE_ITEM.
    void npcSpellExtras(LocalRealmNpc& n,const LocalSpellDefinition& d,LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
        // P14 Spell::EffectInstaKill at the character (Grasp of Death 32889): SMSG_SPELLINSTAKILLLOG (not under Spirit of Redemption,
        // whose holder the effect leaves alone), then Unit::DealDamage of its whole health - NODAMAGE, no absorb or resist (an
        // instant kill, never scaled; npcDestAreaKill's path).
        if(d.npcInstakillPlayer&&!p.dead&&p.health&&std::none_of(p.statAuras.begin(),p.statAuras.end(),[](const auto& a){return a.spellId==27827u&&a.remainingMs;})) {
            LOG_INFO("[LOCAL_NPC_SPELL] instakill npc=",n.guid," spell=",d.id," player=",p.guid);
            setNotice(kLocalNoticeInstakillLog,p.guid,n.guid,d.id,n); // P20 LAN272 SMSG_SPELLINSTAKILLLOG
            npcAuraDamage(n,p,d.id,1u,p.health,players,true,false);
            return;
        }
        if(d.npcPowerBurn.set&&!p.dead&&p.resourceType==LocalResourceType::Mana) {
            // Spell::EffectPowerBurn: the mana taken, then that amount times
            // the multiplier as damage of the spell's school.
            const uint32_t burned=std::min(p.mana,uint32_t(std::max(0,npcEffectAmount(n,d,d.npcPowerBurn))));
            p.mana-=burned;
            const uint32_t damage=uint32_t(std::min<float>(1000000.f,float(burned)*std::max(0.f,d.npcPowerBurnMultiplier)));
            LOG_INFO("[LOCAL_NPC_SPELL] powerburn npc=",n.guid," spell=",d.id," target=",p.guid," burned=",burned," damage=",damage);
            if(damage)npcSpellHit(n,p,d,players,false,false,1.f,int64_t(damage));
        }
        // Spell::EffectPowerBurn of POWER_RAGE / POWER_ENERGY: only a target whose active power it is
        // (HasActivePowerType); ModifyPower takes rage in tenths (the character's displayed rage is a tenth of it), and the
        // power taken times the effect's value multiplier is the damage.
        if(!p.dead&&((d.npcPowerBurnRage.set&&p.resourceType==LocalResourceType::Rage)||(d.npcPowerBurnEnergy.set&&p.resourceType==LocalResourceType::Energy))) {
            const bool rage=p.resourceType==LocalResourceType::Rage;
            const uint32_t amount=uint32_t(std::max(0,npcEffectAmount(n,d,rage?d.npcPowerBurnRage:d.npcPowerBurnEnergy)));
            const uint32_t taken=rage?std::min(p.mana,(amount+9u)/10u):std::min(p.mana,amount);
            const uint32_t burned=rage?std::min(amount,taken*10u):taken;
            p.mana-=taken;
            const uint32_t damage=uint32_t(std::min<float>(1000000.f,float(burned)*std::max(0.f,rage?d.npcPowerBurnRageMultiplier:d.npcPowerBurnEnergyMultiplier)));
            LOG_INFO("[LOCAL_NPC_SPELL] powerburn npc=",n.guid," spell=",d.id," target=",p.guid," power=",rage?1:3," burned=",burned," damage=",damage);
            if(damage)npcSpellHit(n,p,d,players,false,false,1.f,int64_t(damage));
        }
        if(d.npcPowerDrain.set&&!p.dead&&p.resourceType==LocalResourceType::Mana) {
            // Spell::EffectPowerDrain: the mana taken; the caster gains it
            // times the multiplier when it runs on mana itself.
            const uint32_t drained=std::min(p.mana,uint32_t(std::max(0,npcEffectAmount(n,d,d.npcPowerDrain))));
            p.mana-=drained;
            if(n.npcManaReady&&n.npcMaxMana)n.npcMana=std::min(n.npcMaxMana,n.npcMana+uint32_t(std::min<float>(1000000.f,float(drained)*std::max(0.f,d.npcPowerDrainMultiplier))));
            LOG_INFO("[LOCAL_NPC_SPELL] powerdrain npc=",n.guid," spell=",d.id," target=",p.guid," drained=",drained);
        }
        if(d.npcDispelType&&!d.npcAllyDispel&&!p.dead) {
            // Spell::EffectDispel by a hostile caster: up to `count` of the
            // character's helpful auras of the dispel type, drawn at random.
            std::vector<size_t> candidates;
            for(size_t i=0;i<p.statAuras.size();++i)if(const auto* a=content->spell(p.statAuras[i].spellId);a&&p.statAuras[i].remainingMs&&(d.npcDispelType==7?a->dispelType>=1&&a->dispelType<=4:a->dispelType==d.npcDispelType)&&!a->passive)candidates.push_back(i); // P14 DISPEL_ALL
            uint32_t removed=0;
            while(!candidates.empty()&&removed<d.npcDispelCount) {
                const size_t pick=meleeRoll(uint32_t(candidates.size()-1));
                dispelLog(n.guid,p.guid,d.id,p.statAuras[candidates[pick]].spellId,false,n.mapId,n.instanceId,n.x,n.y,n.z); // P20 LAN269
                p.statAuras[candidates[pick]].remainingMs=0;candidates.erase(candidates.begin()+long(pick));++removed;
            }
            LOG_INFO("[LOCAL_NPC_SPELL] dispel npc=",n.guid," spell=",d.id," target=",p.guid," type=",unsigned(d.npcDispelType)," removed=",removed);
        }
        // spell_pri_mana_burn's AfterHit: the hit unit's fear and polymorph auras go.
        if(d.npcAfterHitPurgeMask&&!p.dead)npcPurgeMechanics(p,d.npcAfterHitPurgeMask,0);
        if(d.npcDispelMechanic&&!p.dead) {
            // Spell::EffectDispelMechanic (2.48: the reference's reading - every
            // aura of the character whose GetAllEffectsMechanicMask meets the
            // mechanic, the mount included; one alone at a raw BasePoints of 1).
            const uint32_t removed=npcPurgeMechanics(p,1ULL<<d.npcDispelMechanic,0,d.npcDispelMechanicCount);
            LOG_INFO("[LOCAL_NPC_SPELL] dispelmechanic npc=",n.guid," spell=",d.id," target=",p.guid," mechanic=",unsigned(d.npcDispelMechanic)," removed=",removed);
        }
        if(d.npcCharge&&d.npcTargetShape==0&&!n.dead&&!p.dead&&!localNpcStunned(n))npcChargeTo(n,d,p.x,p.y,p.z,p.guid); // 3.15: an area spell's charge ran once at the cast
        if(d.npcThreatPct)modifyThreatPct(n,p.guid,std::max<int32_t>(-100,d.npcThreatPct));
        // spell_scholomance_fixate_aura: the caster's victim is the aura's target while the aura lasts.
        if(d.npcFixate&&!p.dead&&(d.npcFixateMs||d.durationMs)){n.fixateGuid=p.guid;n.fixateMs=d.npcFixateMs?d.npcFixateMs:d.durationMs;
            // spell_gen_fixate: the follow-up's creature-side auras (its mechanic immunity, haste) on the caster.
            if(d.npcFixateSelfSpell&&(d.npcFixateImmunityMask||d.npcFixateHastePct)) {
                npcEraseBuffs(n,[&](const LocalNpcBuff& b){return b.spellId==d.npcFixateSelfSpell;});
                if(n.npcBuffs.size()<kLocalMaxNpcBuffs) {
                    LocalNpcBuff b;b.spellId=d.npcFixateSelfSpell;b.casterGuid=p.guid;b.durationMs=b.remainingMs=n.fixateMs;
                    b.mechanicImmunity=d.npcFixateImmunityMask;b.hastePct=d.npcFixateHastePct;n.npcBuffs.push_back(b);
                }
            }}
        // P14 Soulbind 36153 (the generator's script_split_bond): Map::ScriptsStart's CAST_SPELL TARGET_TO_SOURCE - the hit character
        // casts 36141 at the creature, not triggered: Spell::CheckCast refuses it while the character is stunned, fleeing or confused
        // (no ALLOW_WHILE attribute); the creature's immunity, then MagicSpellHitResult of the character's physical spell (no binary
        // term). A hit replaces the creature's other 36141 (Aura::CanStackWith: no periodic effect): its SPLIT_DAMAGE_PCT with the
        // character as the caster for the aura's duration (npcAbsorbDamage, npcSplitDamagePlayer); 36141's DUMMY at the character
        // does nothing.
        if(d.npcBondSpellId&&!p.dead&&p.health&&!n.dead&&n.health&&!(localPlayerControl(p,*content)&0xdu)) {
            LocalSpellDefinition bond;bond.id=d.npcBondSpellId;bond.schoolMask=1;bond.durationMs=d.npcBondMs;
            const auto* def=content->npc(n.entry);
            const auto outcome=def&&localNpcImmuneToSpell(*def,n,bond,false)?LocalMeleeOutcome::Immune:playerSpellHitOutcome(p,n,bond);
            if(outcome==LocalMeleeOutcome::Hit) {
                npcEraseBuffs(n,[&](const LocalNpcBuff& b){return b.spellId==bond.id;});
                if(n.npcBuffs.size()<kLocalMaxNpcBuffs) {
                    LocalNpcBuff b;b.spellId=bond.id;b.casterGuid=p.guid;b.durationMs=b.remainingMs=d.npcBondMs;b.splitPct=d.npcBondPct;b.splitSchool=d.npcBondSchool;
                    n.npcBuffs.push_back(b);
                }
            }
            LOG_INFO("[LOCAL_NPC_SPELL] soulbind npc=",n.guid," spell=",d.id," player=",p.guid," bond=",bond.id," outcome=",unsigned(outcome));
        }

        // ten million threat on it and attack it; the aura's removal takes the threat back.
        // spell_gen_animal_blood::OnApply: the holder keeps one Animal Blood, the latest caster's.
        if(d.id==kLocalAnimalBlood&&!p.dead)std::erase_if(p.harmfulAuras,[&](const auto& a){return a.spellId==kLocalAnimalBlood&&a.casterGuid!=n.guid;});
        if(d.id==kLocalCallOfTheFalcon&&!p.dead&&d.durationMs) {
            FalconCall call;call.player=p.guid;call.remainingMs=d.durationMs;
            for(auto& m:npcs)if(m.entry==kLocalBloodfalcon&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==p.mapId&&m.instanceId==p.instanceId&&
                distance2(m.x,m.y,m.z,p.x,p.y,p.z)<=80.f*80.f&&call.falcons.size()<16) {
                addThreat(m,p.guid,10000000);if(!m.targetGuid)m.targetGuid=p.guid;call.falcons.push_back(m.guid);
            }
            if(!call.falcons.empty()&&falconCalls.size()<32)falconCalls.push_back(std::move(call));
        }
        if(d.npcKillCredit)npcKillCredit(p,d.npcKillCredit);
        // P14 Spell::EffectHealPct at the character: CountPctFromMaxHealth through SpellHealingBonusTaken (localPlayerHealingTaken) and
        // the heal absorbs. NOT kept: the creature's own SpellHealingBonusDone modifiers.
        if(d.npcPlayerHealPct&&!p.dead&&p.health) {
            const uint32_t amount=localPlayerHealingTaken(p,*content,uint32_t(std::min<uint64_t>(1000000,uint64_t(p.maxHealth)*d.npcPlayerHealPct/100)));
            const auto before=p.health;
            p.health=uint32_t(std::min<uint64_t>(p.maxHealth,uint64_t(p.health)+healAbsorb(p,amount)));
            LocalCombatEvent heal{0,n.guid,p.guid,d.id,p.mapId,p.instanceId,amount,p.health-before,0,LocalCombatEventKind::DirectHeal,false,0,LocalMeleeOutcome::Hit};
            heal.positiveSpell=true;emitCombatEvent(heal,players);
        }
        // P14 Spell::EffectEnergize / EffectEnergizePct of POWER_MANA at the character: only when mana is its active power
        // (HasActivePowerType) and it has any (GetMaxPower), capped at the maximum.
        if((d.npcPlayerEnergize.set||d.npcPlayerEnergizePct)&&!p.dead&&p.health&&p.resourceType==LocalResourceType::Mana&&p.maxMana) {
            uint64_t gain=0;
            if(d.npcPlayerEnergize.set)gain+=uint64_t(std::max(0,npcEffectAmount(n,d,d.npcPlayerEnergize)));
            if(d.npcPlayerEnergizePct)gain+=uint64_t(p.maxMana)*d.npcPlayerEnergizePct/100;
            const auto before=p.mana;p.mana=uint32_t(std::min<uint64_t>(p.maxMana,uint64_t(p.mana)+gain));
            energizeLog(n.guid,p,d.id,uint32_t(std::min<uint64_t>(gain,1000000)),p.mana-before,true,players); // P20 LAN272 SMSG_SPELLENERGIZELOG
            LOG_INFO("[LOCAL_NPC_SPELL] player energize npc=",n.guid," spell=",d.id," target=",p.guid," gained=",p.mana-before);
        }
        if(d.npcCreateItem&&!p.dead) {
            // Spell::EffectCreateItem: the item goes to the target's bags (a
            // full inventory keeps the item back, as DoCreateItem's failure does).
            if(addItem(p,*content,d.npcCreateItem,d.npcCreateItemCount))questStatus(p,*content);
            LOG_INFO("[LOCAL_NPC_SPELL] createitem npc=",n.guid," spell=",d.id," target=",p.guid," item=",d.npcCreateItem);
        }
        if(d.npcTrickOrTreat&&!p.dead)trickOrTreat(p,d.id);
        // spell_q10041_q10040_who_are_they: the hit player's own triggered disguise by its gender.
        if(d.id==kLocalBraziersHitSpell&&!p.dead)braziersHit(p); // 4.1434 spell_braziers_hit
        if(d.npcQuestDisguise&&!p.dead)if(const auto* g=localGenderDisguise(d.id))if(const auto* disguise=content->spell(p.gender?g->female:g->male)) { // 4.1449 by the trigger
            const bool applied=localApplyItemTriggeredAura(p,*content,*disguise,p.guid);
            if(applied)stats(p,*content,false);
            LOG_INFO("[LOCAL_NPC_SPELL] quest-disguise npc=",n.guid," spell=",d.id," aura=",disguise->id," target=",p.guid," applied=",applied?1:0);
        }
        // Spell::EffectSendTaxi: the player flies the path (Player::ActivateTaxiPathTo).
        if(d.npcSendTaxiPath&&!p.dead)npcSendTaxi(n,d,p);
        // Spell::EffectTeleportUnits: Player::TeleportTo the row (same map,
        // the generator's rule), a near teleport as the local portals take it.
        // P14 or a continent's row on another map (TELEPORT_CONTINENTS): the character's transfer there.
        if(d.npcTeleport)npcTeleportPlayerTo(n,d,p);
        // Spell::EffectTeleUnitsFaceCaster: NearTeleportTo the destination
        // around the caster (npcDestPosition: the radius at a random angle, at
        // least the caster's combat reach, an obstructed line keeping the
        // caster's spot), facing the caster; not while flying.
        if(d.npcTeleportFaceCaster&&!p.dead&&!p.flight.active&&p.mapId==n.mapId) {
            float x=n.x,y=n.y,z=n.z,o=n.orientation;
            npcDestPosition(n,d.npcTeleportFaceCaster,d.npcTeleportDistance,&p,nullptr,x,y,z,o,&d);
            p.x=x;p.y=y;p.z=z;p.orientation=std::atan2(n.y-y,n.x-x);
            p.transportEntry=0;++p.positionRevision;finishLocalTeleport(p,*content);
            LOG_INFO("[LOCAL_NPC_SPELL] teleport-face-caster npc=",n.guid," spell=",d.id," target=",p.guid," x=",p.x," y=",p.y," z=",p.z);
        }
        // Spell::EffectTeleportUnits to TARGET_DEST_CASTER_FRONT / _BACK:
        // NearTeleportTo the effect radius (at least the caster's combat
        // reach) in that direction from the caster, an obstructed line keeping
        // the caster's spot, with the destination's facing - the caster's (the
        // explicit target's own when the caster faces 0); not while flying.
        if(d.npcTeleportCasterDest&&!p.dead&&!p.flight.active&&p.mapId==n.mapId) {
            float x=n.x,y=n.y,z=n.z,o=n.orientation;
            npcDestPosition(n,d.npcTeleportCasterDest,d.npcTeleportDistance,&p,nullptr,x,y,z,o,&d);
            p.x=x;p.y=y;p.z=z;if(o!=0.f)p.orientation=o;
            p.transportEntry=0;++p.positionRevision;finishLocalTeleport(p,*content);
            LOG_INFO("[LOCAL_NPC_SPELL] teleport-caster-dest npc=",n.guid," spell=",d.id," target=",p.guid," x=",p.x," y=",p.y," z=",p.z);
        }
        // The caster to its target's position (TARGET_DEST_TARGET_ENEMY) or
        // behind it at the effect radius, at least the target's combat reach
        // (TARGET_DEST_TARGET_BACK: MovePositionToFirstCollision at pi).
        if(d.npcTeleportSelf&&!n.dead) {
            float x=p.x,y=p.y;
            if(d.npcTeleportSelf==65){const float dist=std::max(d.npcTeleportDistance,kLocalDefaultCombatReach);
                x=p.x+std::cos(p.orientation+3.14159265f)*dist;y=p.y+std::sin(p.orientation+3.14159265f)*dist;}
            // P14 TARGET_DEST_TARGET_RANDOM (74): a random angle at radius x rand_norm from the target, MovePositionToFirstCollision,
            // the target's facing kept by the destination (SelectImplicitTargetDestTargets; EffectTeleportUnits' NearTeleportTo) - Blink 46463.
            if(d.npcTeleportSelf==74){float z=p.z,o=p.orientation;npcDestPosition(n,kLocalNpcDestTargetRandom,d.npcTeleportDistance,&p,nullptr,x,y,z,o,&d);
                n.x=x;n.y=y;n.z=z;n.orientation=o;}
            else{n.x=x;n.y=y;n.z=p.z;n.orientation=std::atan2(p.y-n.y,p.x-n.x);}
            LOG_INFO("[LOCAL_NPC_SPELL] teleport-self npc=",n.guid," spell=",d.id," to=",n.x,",",n.y);
        }
        // Spell::EffectForceCast: the player casts the utility spell on
        // itself (the generator admits utility and cosmetic spells alone).
        if(d.npcForceCastSpellId&&!p.dead)if(const auto* inner=content->spell(d.npcForceCastSpellId);inner&&npcSpellUsable(inner,1)) {
            LOG_INFO("[LOCAL_NPC_SPELL] forcecast npc=",n.guid," spell=",d.id," inner=",inner->id," target=",p.guid);
            // a summon the character makes (playerSpellSummon: beside it, or at the spell_target_position).
            // EffectForceCast's explicit target is the forcing creature: a summon beside it (TARGET_DEST_TARGET_*), and the
            // forced spell's KILL_CREDIT2 at the character (The Perfect Dissemblance's 48655).
            // P14 F2r6 Spell::EffectForceCastWithValue (141): the forced character casts the harm-on-allies damage with the effect's rolled value.
            if(d.npcForceCastHasValue&&inner->npcTargetShape==7)npcForcedAllyHarm(n,d,*inner,p,players);
            else if(inner->npcSummonEntry) {
                const float at[3]={n.x,n.y,n.z};
                playerSpellSummon(p,*inner,players,at,n.orientation);
                if(inner->npcSelfKillCredit)npcKillCredit(p,inner->npcSelfKillCredit);
            }
            else if(inner->npcUtility)npcSpellExtras(n,*inner,p,players);
        }
    }
    /// P14 F2r6 Spell::EffectForceCastWithValue (SPELL_EFFECT_FORCE_CAST_WITH_VALUE 141): the hit character casts the triggered spell with
    /// SPELLVALUE_BASE_POINT0..2 = the effect's rolled damage (CastSpell with custom values, triggered) - school damage at TARGET_SRC_CASTER +
    /// TARGET_UNIT_SRC_AREA_ALLY (the harm-on-allies shape): the characters around it, itself included, each take the value at their own magic hit
    /// roll (the periodic by-target tick's loop). Bloodbolt 41065's forced 41067 (Gurtogg's Bloodboil target hurts the allies beside it).
    /// GERATEN: the damage is the creature's (npcSpellEffectsOn of the caster npc, as the by-target tick), not the character's own spell power (~90 %).
    void npcForcedAllyHarm(LocalRealmNpc& n,const LocalSpellDefinition& d,const LocalSpellDefinition& inner,LocalRealmPlayer& target,const std::vector<LocalRealmPlayer*>& players) {
        if(target.dead||!target.health)return;
        const int32_t rolled=d.npcForceCastValue+(d.npcForceCastValueHigh>d.npcForceCastValue?int32_t(meleeRoll(uint32_t(d.npcForceCastValueHigh-d.npcForceCastValue))):0);
        const uint32_t value=uint32_t(std::max(0,rolled));
        LocalSpellDefinition custom=inner;
        custom.damageMax=value+(inner.damageMax>inner.damage?inner.damageMax-inner.damage:0u);custom.damage=value;
        const float radius=inner.npcAreaRadius+kLocalDefaultCombatReach;
        const uint32_t party=inner.npcAllyParty?partyOf(target.guid):0;
        for(auto* ally:players) {
            if(!ally||ally->dead||!ally->health||ally->mapId!=target.mapId||ally->instanceId!=target.instanceId||ally->flight.active)continue;
            if(distance2(ally->x,ally->y,ally->z,target.x,target.y,target.z)>radius*radius)continue;
            if(inner.npcAllyParty&&ally!=&target&&(!party||partyOf(ally->guid)!=party))continue;
            emitCombatEvent(localNpcSpellPhase(n,inner,LocalCombatEventKind::SpellCast,ally->guid),players);
            const int32_t difference=int32_t(ally->level)-int32_t(target.level);
            const int32_t hitPercent=difference<3?96-difference:94-(difference-2)*7;
            const bool missed=inner.sourceDamageClass==1&&!inner.sourceAlwaysHit&&meleeRoll()+1<uint32_t(10000-std::clamp(hitPercent*100,100,10000));
            npcSpellEffectsOn(n,custom,*ally,players,false,missed,0,1.f);
            emitCombatEvent(localNpcSpellPhase(n,inner,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
            if(n.dead)break;
        }
        LOG_INFO("[LOCAL_NPC_SPELL] forcecast-with-value npc=",n.guid," spell=",d.id," inner=",inner.id," target=",target.guid," value=",value);
    }
    /// 4.1377 Spell::DoTriggersOnSpellHit's SPELL_LINK_HIT rows (localNpcHitLinks) at a hit character: a
    /// negative entry is Unit::RemoveAurasDueToSpell, a positive one the character's triggered cast on
    /// itself - the generator admits Spell::EffectForceCast's utility spells and its own teleport.
    void npcHitLinksOnPlayer(LocalRealmNpc& n,const LocalSpellDefinition& d,LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
        const auto* links=localNpcHitLinks(d.npcCasterPartOf?d.npcCasterPartOf:d.id);
        if(!links)return;
        for(const auto e:*links) {
            if(e<0) {
                const uint32_t aura=uint32_t(-e);
                std::erase_if(npcPeriodic,[&](const auto& a){const bool gone=a.target==p.guid&&a.spell==aura;if(gone){npcControlEnded(a,&p);npcAuraRemoved(a);}return gone;});
                LOG_INFO("[LOCAL_NPC_SPELL] hit-link remove npc=",n.guid," spell=",d.id," aura=",aura," target=",p.guid);
                continue;
            }
            const auto* inner=content->spell(uint32_t(e));
            if(p.dead||!inner||!npcSpellUsable(inner,1))continue;
            LOG_INFO("[LOCAL_NPC_SPELL] hit-link cast npc=",n.guid," spell=",d.id," inner=",inner->id," target=",p.guid);
            if(inner->npcMovement==kLocalNpcMoveTeleport)npcTeleportPlayerTo(n,*inner,p);
            // P14 f7 a SUMMON the unit hit makes at itself (Spell::EffectSummonType's caster is the hit character: playerSpellSummon at its own
            // spot and facing - Rancid Mushroom 38650 -> 38651).
            else if(inner->npcSummonEntry){const float at[3]={p.x,p.y,p.z};playerSpellSummon(p,*inner,players,at,p.orientation);}
            else if(inner->npcUtility)npcSpellExtras(n,*inner,p,players);
            // F6r4 the hit character's own timed aura (the generator's HIT_LINK_PLAYER_AURA_KINDS: Fixate 12021's MOD_MELEE_HASTE at its caster, the
            // character hit - Charge 24023): npcAuraApply puts it on the character with the spell's duration.
            else if(npcSpellHasAura(*inner)&&!inner->npcGroundAura)npcAuraApply(n,p,*inner,players,false,false);
        }
    }
    /// 4.1377 the same rows at a hit creature: its auras of a negative entry go. 4.1382 a positive entry of a
    /// positive self (or ally) spell: the creature hit casts it on itself (the generator admits self buffs, heals and
    /// its own death there; a hostile spell's positive entry reaches only characters).
    void npcHitLinksOnNpc(const LocalSpellDefinition& d,LocalRealmNpc& m,const std::vector<LocalRealmPlayer*>& players) {
        const auto* links=localNpcHitLinks(d.npcCasterPartOf?d.npcCasterPartOf:d.id);
        if(!links)return;
        for(const auto e:*links) {
            if(e>0) {
                const auto* inner=content->spell(uint32_t(e));
                if(!d.npcPositive||!inner||!npcSpellUsable(inner,1)||m.dead)continue;
                // P14 F7 an object the creature hit summons at the nearest creature of the spell's entry (the generator's ENTRY_DESTS object): the Darkclaw
                // Bat's Summon Darkclaw Guano 43307 behind 62068 - the hit unit's own cast, the search failing the cast when no entry is near.
                if(inner->npcSummonObjectEntry){
                    LOG_INFO("[LOCAL_NPC_SPELL] hit-link object spell=",d.id," inner=",inner->id," target=",m.guid);
                    npcSpellSummonObject(m,*inner,m.guid,players);
                    continue;
                }
                if(!inner->npcPositive)continue;
                LOG_INFO("[LOCAL_NPC_SPELL] hit-link cast spell=",d.id," inner=",inner->id," target=",m.guid);
                npcApplyPositive(m,m,*inner,players);
                continue;
            }
            const uint32_t aura=uint32_t(-e);
            npcEraseBuffs(m,[&](const LocalNpcBuff& b){return b.spellId==aura;});
            LOG_INFO("[LOCAL_NPC_SPELL] hit-link remove spell=",d.id," aura=",aura," target=",m.guid);
        }
    }
    /// 4.1379 a creature's Intervene at its ally: Spell::EffectCharge to it (an ally of itself stays put), then the
    /// ADD_CASTER_HIT_TRIGGER aura - one per caster, its charges and the amount's chance (npcMeleeRedirectNpc).
    void npcIntervene(LocalRealmNpc& n,LocalRealmNpc& m,const LocalSpellDefinition& d) {
        if(m.dead||!m.health)return;
        if(&m!=&n&&!n.dead&&!localNpcStunned(n))npcChargeTo(n,d,m.x,m.y,m.z,m.guid);
        npcEraseBuffs(m,[&](const LocalNpcBuff& b){return b.spellId==d.id&&b.casterGuid==n.guid;});
        LocalNpcBuff b;b.spellId=d.id;b.remainingMs=b.durationMs=d.durationMs;b.casterGuid=n.guid;
        b.interveneCharges=d.npcInterveneCharges;b.interveneRedirectPct=d.npcInterveneRedirectPct;
        if(m.npcBuffs.size()<kLocalMaxNpcBuffs)m.npcBuffs.push_back(b);
        LOG_INFO("[LOCAL_NPC_SPELL] intervene npc=",n.guid," spell=",d.id," ally=",m.guid);
    }
    /// 4.1379 Unit::GetMeleeHitRedirectTarget for a character's swing at a creature: the victim's Intervene auras,
    /// each whose creature caster the character may attack, in its line of sight; the amount's chance,
    /// DropCharge(AURA_REMOVE_BY_EXPIRE), and the caster takes the attack.
    LocalRealmNpc* npcMeleeRedirectNpc(const LocalRealmPlayer& p,LocalRealmNpc& victim) {
        for(auto& b:victim.npcBuffs) {
            if(!b.interveneCharges||!b.remainingMs||!b.casterGuid||b.casterGuid==victim.guid)continue;
            auto* magnet=npc(b.casterGuid);
            if(!magnet||magnet->dead||!magnet->health||magnet->npcDespawned||magnet->mapId!=p.mapId||magnet->instanceId!=p.instanceId||!npcCanAttack(p,*magnet)||
               (!collision.inert()&&!collision.isInLineOfSight(p.mapId,p.x,p.y,p.z+2.f,magnet->x,magnet->y,magnet->z+2.f,false)))continue;
            if(b.interveneRedirectPct<100&&meleeRoll(99)>=b.interveneRedirectPct)continue;
            if(!--b.interveneCharges)b.remainingMs=0;
            LOG_INFO("[LOCAL_REDIRECT] player=",p.guid," victim=",victim.guid," magnet=",magnet->guid," spell=",b.spellId);
            return magnet;
        }
        return &victim;
    }
    /// 2.79 spell_hallows_end_trick_or_treat on the hit player: the caster
    /// casts Trick (24714) or Treat (24715) at 50 % (roll_chance_i), then
    /// Tricked or Treated (24755). Treat creates the Treat Bag (a full
    /// inventory keeps it back, as DoCreateItem's failure does).
    /// 4.1796 found again: Trick's own SCRIPT_EFFECT has no script, but its spell_linked_spell row (24714 -> 24750,
    /// SPELL_LINK_HIT) has the hit player cast Trick 24750 on itself - spell_hallows_end_trick, the urand(0, 7) costume by
    /// its gender (localItemRandomCostume's Random Costume row, the same script) on the player.
    void trickOrTreat(LocalRealmPlayer& p,uint32_t spellId) {
        const bool treat=meleeRoll(99)>=50;
        bool added=false;
        if(treat){added=addItem(p,*content,kLocalTreatItem,1);if(added)questStatus(p,*content);}
        else if(const auto* row=localItemRandomCostume(24720u)) {
            const uint32_t pick=meleeRoll(7u);
            if(const auto* child=content->spell(p.gender?row->female[pick]:row->male[pick]);child&&child->unsupportedReason.empty()&&
               localApplyItemTriggeredAura(p,*content,*child,p.guid))stats(p,*content,false);
        }
        p.trickedOrTreatedMs=kLocalTrickedOrTreatedMs;
        LOG_INFO("[LOCAL_HOLIDAY] trick-or-treat spell=",spellId," player=",p.guid," treat=",treat?1:0," added=",added?1:0);
    }
    /// Player::ActivateTaxiPathTo for a spell-sent flight: the player leaves
    /// from the path's first node and lands at its destination node, free of
    /// charge; nothing happens while travelling, mounted on a vehicle, in an
    /// instance or in combat with a cast bar up.
    void npcSendTaxi(LocalRealmNpc& n,const LocalSpellDefinition& d,LocalRealmPlayer& p) {
        if(p.flight.active||p.transportEntry||p.vehicleGuid||p.instanceId||p.dead||!p.health||!travel.loaded())return;
        LocalFlightState flight;
        if(!travel.beginFlightPath(d.npcSendTaxiPath,flight)){LOG_WARNING("[LOCAL_NPC_SPELL] sendtaxi spell=",d.id," path=",d.npcSendTaxiPath," refused: no such path");return;}
        uint32_t mapId=p.mapId;float x=p.x,y=p.y,z=p.z,o=p.orientation;
        if(!travel.samplePath(flight.pathId,0.f,mapId,x,y,z,o)||mapId!=p.mapId)return;
        flight.originMap=p.mapId;flight.originX=p.x;flight.originY=p.y;flight.originZ=p.z;flight.originOrientation=p.orientation;
        p.x=x;p.y=y;p.z=z;++p.positionRevision;finishLocalTeleport(p,*content);
        p.flight=flight;p.attackTarget=0;
        if(p.castingSpellId)clearCast(p,LocalCastStatus::Interrupted);
        LOG_INFO("[LOCAL_NPC_SPELL] sendtaxi npc=",n.guid," spell=",d.id," target=",p.guid," path=",d.npcSendTaxiPath," to=",flight.destinationNode);
    }
    /// 4.270 Player::ActivateTaxiPathTo(path, spell) of a character's own spell
    /// (Spell::EffectSendTaxi): refused in combat, stunned or rooted; the cast
    /// case dismounts, interrupts another cast and charges the path's price.
    void spellSendTaxi(LocalRealmPlayer& p,uint32_t pathId,uint32_t spellId) {
        if(p.flight.active||p.transportEntry||p.vehicleGuid||p.instanceId||p.dead||!p.health||!travel.loaded())return;
        if(combatActive(p)||(localPlayerControl(p,*content)&(1u|2u))){LOG_INFO("[LOCAL_ITEM_USE] sendtaxi player=",p.guid," spell=",spellId," refused: busy");return;}
        const auto* route=travel.path(pathId);
        if(!route||route->cost>p.money)return;
        LocalFlightState flight;
        if(!travel.beginFlightPath(pathId,flight))return;
        uint32_t mapId=p.mapId;float x=p.x,y=p.y,z=p.z,o=p.orientation;
        if(!travel.samplePath(flight.pathId,0.f,mapId,x,y,z,o)||mapId!=p.mapId)return;
        flight.originMap=p.mapId;flight.originX=p.x;flight.originY=p.y;flight.originZ=p.z;flight.originOrientation=p.orientation;
        p.mountSpellId=0;p.money-=route->cost;
        p.x=x;p.y=y;p.z=z;++p.positionRevision;finishLocalTeleport(p,*content);
        p.flight=flight;p.attackTarget=0;
        if(p.castingSpellId&&p.castingSpellId!=spellId)clearCast(p,LocalCastStatus::Interrupted);
        LOG_INFO("[LOCAL_ITEM_USE] sendtaxi player=",p.guid," spell=",spellId," path=",pathId," to=",flight.destinationNode);
    }
    /// Spell::EffectInterruptCast / EffectKnockBack on a player who was hit.
    void npcSpellSideEffects(LocalRealmNpc& n,const LocalSpellDefinition& d,LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
        (void)players;
        // Unit::IsImmunedToSpellEffect: the interrupt effect's mechanic against the character's MECHANIC_IMMUNITY
        // (Burning Determination's 54748 spends its charge on it).
        const uint8_t interruptMechanic=d.npcInterruptEffect<3&&d.effectMechanic[d.npcInterruptEffect]?d.effectMechanic[d.npcInterruptEffect]:d.mechanic;
        if(d.npcInterrupt&&p.castingSpellId&&interruptMechanic&&interruptMechanic<32&&((playerMechanicImmunity(p)>>interruptMechanic)&1u)) {
            for(auto& a:p.statAuras)if(a.spellId==54748&&a.remainingMs&&a.procCharges){if(!--a.procCharges)a.remainingMs=0;break;}
            return;
        }
        // Spell::EffectInterruptCast: only a cast in progress whose PreventionType is SILENCE and whose InterruptFlags
        // (a generic cast) or ChannelInterruptFlags (a channel) carry the INTERRUPT bit 0x8 is interrupted and its school
        // locked; any other cast (a profession, Hearthstone, a non-silence spell) goes on.
        const auto* interruptedSpell=d.npcInterrupt&&p.castingSpellId?content->spell(p.castingSpellId):nullptr;
        static_assert(kLocalPreventionSilence==1);
        const bool interruptible=interruptedSpell&&localCastInterruptibleByEffect(interruptedSpell->preventionType,p.castChanneling,
            interruptedSpell->interruptFlags,interruptedSpell->sourceChannelInterruptFlags); // 4.1513 local_combat_rules.hpp
        if(d.npcInterrupt&&p.castingSpellId&&interruptible) {
            burningDetermination(p); // 4.809
            if(const auto* casting=content->spell(p.castingSpellId)) {
                // Unit::ProhibitSpellSchool for the interrupting spell's duration.
                LocalSchoolLockout lock{uint8_t(casting->schoolMask&127u),std::min<uint32_t>(d.durationMs,600000)};
                // ModSpellDuration(..., false, 1 << effIndex): the spell's and the interrupt effect's mechanics
                // against the target's MECHANIC_DURATION_MOD (Focused Casting: interrupt).
                const uint8_t effectMechanic=d.npcInterruptEffect<3?d.effectMechanic[d.npcInterruptEffect]:0;
                const uint32_t mechanics=(d.mechanic&&d.mechanic<32?1u<<d.mechanic:0u)|(effectMechanic&&effectMechanic<32?1u<<effectMechanic:0u);
                if(const int32_t mod=mechanics&&lock.remainingMs?localMechanicDurationMod(p,*content,mechanics):0)
                    lock.remainingMs=uint32_t(std::max<int64_t>(0,int64_t(lock.remainingMs)+int64_t(lock.remainingMs)*mod/100));
                if(lock.schoolMask&&lock.remainingMs) {
                    auto it=std::find_if(p.schoolLockouts.begin(),p.schoolLockouts.end(),[&](const auto& l){return l.schoolMask==lock.schoolMask;});
                    if(it!=p.schoolLockouts.end())it->remainingMs=std::max(it->remainingMs,lock.remainingMs);
                    else if(p.schoolLockouts.size()<kLocalMaxSchoolLockouts)p.schoolLockouts.push_back(lock);
                }
            }
            clearCast(p,LocalCastStatus::Interrupted);
        }
        // P14 a knockback at the explicit target beside an area at its position (npcKnockbackVictimOnly): the others in the area are not moved.
        if((d.npcKnockbackSpeedXY!=0||d.npcKnockbackZ.set)&&!(d.npcKnockbackVictimOnly&&npcAuraVictimGuid&&p.guid!=npcAuraVictimGuid)) { // 4.1772 a negative horizontal speed too
            // No knockback while rooted; a cast in progress is interrupted.
            // Spell::EffectKnockBack: InterruptNonMeleeSpells comes before the speed check, so a knockback of no
            // speed (MiscValue / 10 and damage / 10 at most 0.1) still interrupts the cast.
            if(!(localPlayerControl(p)&2u)) {
                const float speedZ=float(npcEffectAmount(n,d,d.npcKnockbackZ))/10.f;
                if(p.castingSpellId)clearCast(p,LocalCastStatus::Interrupted);
                if(d.npcKnockbackSpeedXY>0.1f||speedZ>0.1f) {
                    const float dx=p.x-n.x,dy=p.y-n.y,len=std::sqrt(dx*dx+dy*dy);
                    p.knockbackCos=len>0.001f?dx/len:1.f;p.knockbackSin=len>0.001f?dy/len:0.f;
                    // Unit::KnockbackFrom with speedXY below zero (38784's -14): the same velocity as |speedXY| towards
                    // the caster - the direction is turned round, the snapshot's speed stays non-negative.
                    if(d.npcKnockbackSpeedXY<0){p.knockbackCos=-p.knockbackCos;p.knockbackSin=-p.knockbackSin;}
                    p.knockbackSpeedXY=std::min(1000.f,std::abs(d.npcKnockbackSpeedXY));p.knockbackSpeedZ=std::min(1000.f,std::max(0.f,speedZ));
                    ++p.knockbackSequence;if(!p.knockbackSequence)p.knockbackSequence=1;
                    LOG_INFO("[LOCAL_NPC_SPELL] knockback npc=",n.guid," spell=",d.id," target=",p.guid," xy=",p.knockbackSpeedXY," z=",p.knockbackSpeedZ);
                }
            }
        }
        if(d.npcDeathGrip&&!p.dead&&!n.dead&&p.castingSpellId&&!((playerMechanicImmunity(p)>>26)&1u)) {
            // P14 spell_dk_death_grip's HandleDummy (49560 at the character): InterruptNonMeleeSpells unless the character is immune
            // to Kick's EFFECT_0 (its MECHANIC_INTERRUPT) - no school lockout.
            clearCast(p,LocalCastStatus::Interrupted);
        }
        if(d.npcPullSpeedXY>0&&!p.dead&&!n.dead) {
            // Spell::EffectPullTowards: MoveJump to the caster's position
            // (1 yd up) at MiscValue / 10 yd/s, speedZ = distance / speedXY x
            // gravity / 2 - an arc landing on the caster. The character's client
            // flies it as a knockback towards the caster.
            // P14 npcDeathGrip: 57604's EffectJumpDest to 49560's TARGET_DEST_CASTER_FRONT - the caster's combat reach in front of
            // it (SelectImplicitCasterDestTargets: CalcRadius 0 -> the object size) - at 50 yd/s, the same arc to that spot.
            float gx=n.x,gy=n.y,gz=n.z+1.f,reach=kLocalDefaultCombatReach;
            if(d.npcDeathGrip){const float size=localCreatureCombatReach(content->npc(n.entry));gx+=std::cos(n.orientation)*size;gy+=std::sin(n.orientation)*size;gz=n.z;reach=0.f;}
            const float dx=gx-p.x,dy=gy-p.y,dz=gz-p.z,len=std::sqrt(dx*dx+dy*dy);
            const float distance=std::max(0.f,std::sqrt(dx*dx+dy*dy+dz*dz)-reach);
            p.knockbackCos=len>0.001f?dx/len:1.f;p.knockbackSin=len>0.001f?dy/len:0.f;
            p.knockbackSpeedXY=std::min(1000.f,d.npcPullSpeedXY);
            p.knockbackSpeedZ=std::min(1000.f,distance/d.npcPullSpeedXY*0.5f*kLocalMovementGravity);
            ++p.knockbackSequence;if(!p.knockbackSequence)p.knockbackSequence=1;
            LOG_INFO("[LOCAL_NPC_SPELL] pull npc=",n.guid," spell=",d.id," target=",p.guid," xy=",p.knockbackSpeedXY," z=",p.knockbackSpeedZ);
        }
    }
    /// The recipients of a hostile creature spell by shape.
    /// Whether a creature spell does anything to the players it reaches (a
    /// pure summon or ground-aura spell reaches nobody).
    static bool npcSpellHasPlayerEffect(const LocalSpellDefinition& d) {
        return d.damage||d.npcWeaponEffect||d.npcWeaponPercent||npcSpellUnitAura(d)||npcSpellHasExtras(d)||d.npcInterrupt||d.npcKnockbackSpeedXY>0||d.npcKnockbackZ.set||d.npcPullSpeedXY>0||
            d.npcTriggerSpellId||d.npcLeech||(d.npcCosmetic&&!d.npcSummonEntry&&!d.npcGroundAura&&!d.npcSummonObjectEntry);
    }
    /// 4.1076 the owned creatures (pets, guardians, totems) of characters the
    /// creature may attack inside a hostile area shape (2 around the caster,
    /// 3 around the target, 4 a cone, 6 around the destination).
    std::vector<uint64_t> npcSpellPetRecipients(LocalRealmNpc& n,const LocalSpellDefinition& d,const LocalRealmPlayer* primary,uint64_t primaryGuid,
                                                const std::vector<LocalRealmPlayer*>& players) {
        std::vector<uint64_t> out;
        if(pets.empty())return out;
        const float reach=localCreatureCombatReach(content->npc(n.entry));
        float cx=n.x,cy=n.y,cz=n.z,radius=d.npcAreaRadius+kLocalDefaultCombatReach;
        if(d.npcTargetShape==2||d.npcTargetShape==4)radius+=reach;
        else if(d.npcTargetShape==3) {
            if(primary){cx=primary->x;cy=primary->y;cz=primary->z;}
            else if(const auto* v=pet(primaryGuid)){cx=v->x;cy=v->y;cz=v->z;}
            else return out;
        }
        else if(d.npcTargetShape==6) {
            if(d.npcAreaAnyUnit&&d.npcDestDb){if(d.npcDestDbMap!=n.mapId)return out;cx=d.npcDestDbX;cy=d.npcDestDbY;cz=d.npcDestDbZ;} // P14
            else if(npcAreaPointSet){cx=npcAreaPointX;cy=npcAreaPointY;cz=npcAreaPointZ;} // 4.1785
            else if(primary){cx=primary->x;cy=primary->y;cz=primary->z;}
            else if(const auto* m=npc(primaryGuid);m&&m!=&n){cx=m->x;cy=m->y;cz=m->z;}
            else if(const auto* v=pet(primaryGuid)){cx=v->x;cy=v->y;cz=v->z;}
        } else return out;
        // P14 the any-unit area (npcAreaAnyUnit): every pet within the radius by the 2D distance (TARGET_CHECK_ENTRY), any owner.
        if(d.npcAreaAnyUnit&&(d.npcTargetShape==2||d.npcTargetShape==6))radius=d.npcAreaRadius;
        const float half=d.npcConeDegrees>0?d.npcConeDegrees*3.14159265f/360.f:0.f;
        for(const auto& v:pets) {
            if(v.dead||!v.health||v.mapId!=n.mapId||v.instanceId!=n.instanceId)continue;
            const auto* owner=localPetOwner(v,players);
            if(!owner||!(d.npcAreaAnyUnit||npcCanAttack(*owner,n)))continue;
            const float dx=v.x-cx,dy=v.y-cy,dz=d.npcAreaAnyUnit?0.f:v.z-cz;
            if(dx*dx+dy*dy+dz*dz>radius*radius)continue;
            if(d.npcTargetShape==4) {
                float angle=std::atan2(dy,dx)-n.orientation;
                while(angle>3.14159265f)angle-=6.2831853f;while(angle<-3.14159265f)angle+=6.2831853f;
                if(std::fabs(angle)>half)continue;
            }
            if(!d.sourceIgnoreLineOfSight&&!collision.isInLineOfSight(n.mapId,cx,cy,cz+2,v.x,v.y,v.z+2,false))continue;
            out.push_back(v.guid);
        }
        return out;
    }
    /// P14 npcVictimDamage: whether the character stands in the caster's area (npcSpellRecipients' shape 2 reach).
    bool npcVictimDamageInArea(const LocalRealmNpc& n,const LocalSpellDefinition& d,const LocalRealmPlayer& p) {
        const float radius=d.npcAreaRadius+localCreatureCombatReach(content->npc(n.entry))+kLocalDefaultCombatReach;
        const float dx=p.x-n.x,dy=p.y-n.y,dz=p.z-n.z;
        return dx*dx+dy*dy+dz*dz<=radius*radius;
    }
    std::vector<LocalRealmPlayer*> npcSpellRecipients(LocalRealmNpc& n,const LocalSpellDefinition& d,LocalRealmPlayer* primary,const std::vector<LocalRealmPlayer*>& players,uint64_t primaryGuid=0) {
        std::vector<LocalRealmPlayer*> out;
        if(!npcSpellHasPlayerEffect(d))return out;
        // 2.40: a utility spell (kill credit, item creation) reaches a friendly player too.
        // P14 a hostile spell's enemy checks (WorldObjectSpellTargetCheck -> Unit::_IsValidAttackTarget, Unit.cpp:10773) skip a
        // passenger its VEHICLE_SEAT_FLAG_PASSENGER_NOT_SELECTABLE seat made unselectable; a utility spell (SpellInfo::CheckTarget's
        // NOT_SELECTABLE refusal is commented out, SpellInfo.cpp:1788) and SPELL_ATTR6_CAN_TARGET_UNTARGETABLE still reach it.
        const auto valid=[&](LocalRealmPlayer* p){return p&&!p->dead&&p->health&&p->mapId==n.mapId&&p->instanceId==n.instanceId&&!p->flight.active&&
            (d.npcUtility||d.npcAreaAnyUnit||((n.dead?(factionHostileFn&&factionHostileFn(*p,n)):npcCanAttack(*p,n))&&(d.sourceCanTargetUntargetable||!playerSeatUnselectable(*p))));};
        // P14 the any-unit area (npcAreaAnyUnit, TARGET_CHECK_ENTRY without conditions): WorldObjectSpellTargetCheck runs no faction or
        // selectability check (Spell.cpp:9103-9150) - every character within the radius, either faction.
        // P14 a dead caster's death cast (Exploding Corpse 58995, Arcane Residue 29109): Unit::_IsValidAttackTarget reads the target's
        // state, not the caster's life (Unit.cpp:10745-10790) - the faction test alone, as 2.65's trigger (the corpse is not attackable itself).
        const auto los=[&](const LocalRealmPlayer& p){return d.sourceIgnoreLineOfSight||collision.isInLineOfSight(n.mapId,n.x,n.y,n.z+2,p.x,p.y,p.z+2,false);};
        // Spell::CheckEffectTarget: a spell with a destination checks the
        // line of sight from that point (m_targets.HasDst), not from the caster.
        const auto losFrom=[&](float x,float y,float z,const LocalRealmPlayer& p){return d.sourceIgnoreLineOfSight||collision.isInLineOfSight(n.mapId,x,y,z+2,p.x,p.y,p.z+2,false);};
        const float reach=localCreatureCombatReach(content->npc(n.entry));
        // TARGET_UNIT_NEARBY_ENEMY: the nearest enemy within range, whatever
        // the explicit target (Spell::SelectImplicitNearbyTargets).
        if(d.npcNearbyEnemy)primary=npcNearestEnemyPlayer(n,d,players);
        // spell_tsh_shadow_bolt: a random unit of the caster's threat list within 100 yd (SelectTarget Random).
        if(d.npcRandomThreatTarget) {
            std::vector<LocalRealmPlayer*> list;
            for(const auto& e:n.threat)if(e.guid)if(auto* p=player(e.guid,players);valid(p)&&distance2(*p,n)<=100.f*100.f)list.push_back(p);
            if(!list.empty())primary=list[list.size()>1?meleeRoll(uint32_t(list.size()-1)):0];
        }
        // P14 F6 spell_black_temple_charge_rage_aura: Unit::SelectNearbyNoTotemTarget(nullptr, yards) - the units within the yards that are
        // attackable and in line of sight, the creature's victim removed, one at random.
        if(d.npcRandomNearbyYards>0.f) {
            std::vector<LocalRealmPlayer*> list;
            for(auto* p:players)if(valid(p)&&p->guid!=n.targetGuid&&distance2(*p,n)<=d.npcRandomNearbyYards*d.npcRandomNearbyYards&&los(*p))list.push_back(p);
            primary=list.empty()?nullptr:list[list.size()>1?meleeRoll(uint32_t(list.size()-1)):0];
        }
        switch(d.npcTargetShape) {
            case 0:if(valid(primary))out.push_back(primary);break;
            case 2:case 4:{
                // Area around the caster (both combat reaches widen it, as
                // WorldObject::IsWithinDist does) or a cone in front of it.
                // P14 the any-unit area: the 2D distance against the bare radius (WorldObjectSpellAreaTargetCheck's TARGET_CHECK_ENTRY
                // range; a creature caster adds no reach, Spell.cpp:9195-9205).
                const float radius=d.npcAreaAnyUnit?d.npcAreaRadius:d.npcAreaRadius+reach+kLocalDefaultCombatReach;
                const float half=d.npcConeDegrees>0?d.npcConeDegrees*3.14159265f/360.f:0.f;
                for(auto* p:players)if(valid(p)) {
                    const float dx=p->x-n.x,dy=p->y-n.y,dz=d.npcAreaAnyUnit?0.f:p->z-n.z;
                    if(dx*dx+dy*dy+dz*dz>radius*radius)continue;
                    if(d.npcTargetShape==4) {
                        float angle=std::atan2(dy,dx)-n.orientation;
                        while(angle>3.14159265f)angle-=6.2831853f;while(angle<-3.14159265f)angle+=6.2831853f;
                        // P14 f7 SPELL_ATTR0_CU_CONE_LINE (WorldObjectSpellConeTargetCheck): Position::HasInLine(target, target size, caster size) -
                        // the half plane ahead (HasInArc(PI)) and |sin(angle)| x the 2D distance inside the two object sizes.
                        if(d.npcConeLine){if(std::fabs(angle)>1.57079633f||std::fabs(std::sin(angle))*std::sqrt(dx*dx+dy*dy)>=reach+kLocalDefaultCombatReach)continue;}
                        else if(std::fabs(angle)>half)continue;
                    }
                    if(!los(*p))continue;
                    out.push_back(p);
                }
                // P14 npcVictimDamage: the explicit target takes the SCHOOL_DAMAGE effect wherever it stands (TARGET_UNIT_TARGET_ENEMY,
                // Spell::SelectImplicitTargetObjectTargets) - added ahead when the area missed it.
                if(d.npcVictimDamage&&d.npcTargetShape==2&&valid(primary)&&std::find(out.begin(),out.end(),primary)==out.end())out.insert(out.begin(),primary);
                break;}
            case 3:{
                if(!valid(primary))break;
                const float radius=d.npcAreaRadius+kLocalDefaultCombatReach;
                for(auto* p:players)if(valid(p)&&distance2(p->x,p->y,p->z,primary->x,primary->y,primary->z)<=radius*radius&&losFrom(primary->x,primary->y,primary->z,*p))out.push_back(p);
                break;}
            case 6:{
                // TARGET_UNIT_DEST_AREA_ENEMY: the enemies around the
                // destination - the explicit target's position (a player, or a
                // creature target), the caster's without one.
                float cx=n.x,cy=n.y,cz=n.z;
                if(npcAreaPointSet){cx=npcAreaPointX;cy=npcAreaPointY;cz=npcAreaPointZ;} // 4.1785 a triggered area at a point
                else if(primary){cx=primary->x;cy=primary->y;cz=primary->z;}
                else if(const auto* m=npc(primaryGuid);m&&m!=&n){cx=m->x;cy=m->y;cz=m->z;}
                // P14 the any-unit area at its TARGET_DEST_DB row: that point, 2D against the bare radius (TARGET_CHECK_ENTRY).
                if(d.npcAreaAnyUnit&&d.npcDestDb){if(d.npcDestDbMap!=n.mapId)break;cx=d.npcDestDbX;cy=d.npcDestDbY;cz=d.npcDestDbZ;}
                const float radius=d.npcAreaAnyUnit?d.npcAreaRadius:d.npcAreaRadius+kLocalDefaultCombatReach;
                for(auto* p:players)if(valid(p)&&distance2(p->x,p->y,d.npcAreaAnyUnit?0.f:p->z,cx,cy,d.npcAreaAnyUnit?0.f:cz)<=radius*radius&&losFrom(cx,cy,cz,*p))out.push_back(p);
                break;}
            default:break;
        }
        if(d.npcChainTargets>1&&d.npcTargetShape==0&&!out.empty()) {
            // Spell::SearchChainTargets: the next-closest enemies within the
            // jump radius (7.5 yd ranged, 10 yd melee and magic; spell_jump_distance
            // overrides), magic chains reaching chainTargets times as far, in
            // line of sight, melee chains only in front of the caster.
            float jump=d.sourceDamageClass==3?7.5f:10.f;
            if(d.npcJumpDistance>0)jump=d.npcJumpDistance;
            const bool far=d.sourceDamageClass==0||d.sourceDamageClass==1||(d.effectMask&0x80);
            const uint32_t jumps=d.npcChainTargets-1;
            std::vector<LocalRealmPlayer*> pool;
            const float search=far?jump*float(jumps):jump;
            for(auto* p:players)if(valid(p)&&p!=primary&&distance2(p->x,p->y,p->z,primary->x,primary->y,primary->z)<=search*search) {
                if(!far){float angle=std::atan2(p->y-n.y,p->x-n.x)-n.orientation;while(angle>3.14159265f)angle-=6.2831853f;while(angle<-3.14159265f)angle+=6.2831853f;if(std::fabs(angle)>3.14159265f/2)continue;}
                pool.push_back(p);
            }
            const LocalRealmPlayer* source=primary;
            for(uint32_t j=0;j<jumps&&!pool.empty();++j) {
                size_t best=pool.size();float bestD=jump*jump;
                for(size_t k=0;k<pool.size();++k){const float dd=distance2(pool[k]->x,pool[k]->y,pool[k]->z,source->x,source->y,source->z);if(dd<=bestD&&(best==pool.size()||dd<distance2(pool[best]->x,pool[best]->y,pool[best]->z,source->x,source->y,source->z))&&los(*pool[k])){best=k;}}
                if(best==pool.size())break;
                out.push_back(pool[best]);source=pool[best];pool.erase(pool.begin()+long(best));
            }
        }
        // a script's OnObjectAreaTargetSelect that removes the caster's victim first (spell_anetheron_sleep).
        if(d.npcExcludeVictim&&d.npcTargetShape!=0)std::erase_if(out,[&](const LocalRealmPlayer* p){return p->guid==n.targetGuid;});
        // spell_mark_of_kazrogal's OnObjectAreaTargetSelect: remove_if(PowerCheck(POWER_MANA, false)) - the units whose
        // power type is not mana leave the list (a druid in a rage or energy form among them).
        if(d.npcManaUsersOnly&&d.npcTargetShape!=0)std::erase_if(out,[](const LocalRealmPlayer* p){return p->resourceType!=LocalResourceType::Mana;});
        // P14 spell_axe_flurry's OnObjectAreaTargetSelect (zulgurub.cpp:31): remove_if(UnitAuraCheck(true, 24020)) - the units under the
        // stun leave the list before RandomResize (the stun rides the spell's own id here: kLocalNpcOwnAuraExcludedSpells).
        if(d.npcOwnAuraExcluded&&d.npcTargetShape!=0)std::erase_if(out,[&](const LocalRealmPlayer* p){return playerHasAura(*p,d.id);});
        if(d.npcMaxTargets&&out.size()>d.npcMaxTargets) {
            // spell_huhuran_poison_bolt: sort(ObjectDistanceOrderPred(caster)), resize - the nearest stay.
            if(d.npcNearestTargets)std::stable_sort(out.begin(),out.end(),[&](const LocalRealmPlayer* a,const LocalRealmPlayer* b){
                return distance2(a->x,a->y,a->z,n.x,n.y,n.z)<distance2(b->x,b->y,b->z,n.x,n.y,n.z);});
            else std::shuffle(out.begin(),out.end(),meleeRandom);
            out.resize(d.npcMaxTargets);
        }
        return out;
    }
    /// 2.69: the entry-selected dummy effects of a creature cast
    /// (localNpcEntryHitDummies): SelectImplicitNearbyTargets takes the
    /// nearest living creature of the entries below the spell's range (2D, the
    /// caster included), SelectImplicitAreaTargets every one within the
    /// effect radius of the caster (2D for TARGET_CHECK_ENTRY). Each unit
    /// reached once runs its SmartAI SpellHit (the caster as invoker), then
    /// the caster's SpellHitTarget. Returns whether any unit was reached.
    /// 2.78: one effect of a creature spell on an entry-selected creature:
    /// school damage (Spell::EffectSchoolDMG, armor for a physical school), a
    /// stun or root, or a school immunity (the aura for the spell's duration).
    /// A hostile effect engages the two when they may fight.
    /// 3.15: a heal on a creature outside npcApplyPositive - the entry heal
    /// (Spell::EffectHeal without bonuses, up to the maximum) and the leech's
    /// gain (EffectHealthLeech's HealBySpell); `sourceGuid` is the healer, a
    /// creature or the character whose proc cast the spell.
    void npcEntryHealCreature(uint64_t sourceGuid,LocalRealmNpc& m,const LocalSpellDefinition& d,uint32_t amount,const std::vector<LocalRealmPlayer*>& players) {
        if(m.dead||!m.health)return;
        amount=npcHealingTaken(m,amount);
        const uint32_t effective=std::min(amount,m.maxHealth-m.health);
        m.health+=effective;
        LocalCombatEvent event{0,sourceGuid,m.guid,d.id,m.mapId,m.instanceId,amount,effective,0,LocalCombatEventKind::DirectHeal};
        event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=2;event.positiveSpell=true;event.schoolMask=d.schoolMask;
        emitCombatEvent(event,players);
        LOG_INFO("[LOCAL_NPC_HEAL] npc=",sourceGuid," spell=",d.id," target=",m.guid," heal=",amount," effective=",effective," entry=1");
        smartFireEvents(m,kLocalSmartEventReceiveHeal,sourceGuid,players,amount);
    }
    /// P14 Spell::EffectKnockBack on the caster itself (npcSelfKnockback: the conditionless TARGET_UNIT_NEARBY_ENTRY's nearest unit,
    /// kLocalNpcNearbyEntrySelfKnockbackSpells). The TARGET_CHECK_ENTRY effect skips the vehicle / boss / giant / knockback-immunity
    /// checks (SpellEffects.cpp:4990-5002); a rooted caster (UNIT_STATE_ROOT) stays; another cast or channel of its own is
    /// interrupted (InterruptNonMeleeSpells); nothing more at speeds of 0.1 or less. Unit::KnockbackFrom(its own x, y) ->
    /// MotionMaster::MoveKnockbackFrom: GetRelativeAngle(own position) is 0 - orientation (atan2(0, 0) = 0), plus pi, and
    /// MovePositionToFirstCollision adds the orientation back - the absolute angle pi, the source read one yard east of it.
    void npcSelfKnockback(LocalRealmNpc& n,const LocalSpellDefinition& d) {
        if(n.dead||!n.health||n.npcRooted||localCreatureTemplateRooted(n.entry)||localNpcRootedByControl(n))return;
        if(n.npcCastingSpellId&&n.npcCastingSpellId!=d.id)npcCancelChannelOrCast(n);
        const float speedZ=float(npcEffectAmount(n,d,d.npcSelfKnockbackZ))/10.f;
        if(d.npcSelfKnockbackSpeedXY<=0.1f&&speedZ<=0.1f)return;
        npcKnockbackFrom(n,n.x+1.f,n.y,d.npcSelfKnockbackSpeedXY,speedZ); // MoveKnockbackFrom: nothing at speedXY <= 0.1
    }
    /// 4.1128 a creature's own school damage from its cast (npcSelfDamage): armor for a
    /// physical school, Unit::DealDamage on itself (a lethal hit is its own kill).
    void npcTakeOwnSpellDamage(LocalRealmNpc& n,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
        uint32_t amount=uint32_t(std::max(0,npcEffectAmount(n,d,d.npcSelfDamage)));
        // P14 spell_gen_default_count_pct_from_max_hp: OnHit SetHitDamage(CountPctFromMaxHealth) ahead of CalculateSpellDamageTaken (49882).
        if(d.npcPctMaxHealthDamage)amount=uint32_t(std::min<uint64_t>(1000000u,uint64_t(n.maxHealth)*d.npcPctMaxHealthDamage/100u));
        if(d.schoolMask==1){const auto* def=content->npc(n.entry);amount=localArmorReducedDamage(amount,def?def->armor:0,n.level);}
        if(!amount||n.dead||!n.health)return;
        const bool lethal=amount>=n.health;
        const auto effective=std::min(amount,n.health);
        if(!lethal)n.health-=amount;
        LocalCombatEvent event{0,n.guid,n.guid,d.id,n.mapId,n.instanceId,amount,effective,0,LocalCombatEventKind::SpellDamage,lethal};
        event.schoolMask=d.schoolMask;event.attackType=LocalCombatAttackType::Magic;emitCombatEvent(event,players);
        if(!lethal)smartFireEvents(n,kLocalSmartEventDamaged,n.guid,players,amount);
        else killNpcByNpc(n,n,players);
    }
    void npcEntryEffect(LocalRealmNpc& n,LocalRealmNpc& m,const LocalSpellDefinition& d,uint8_t effect,const std::vector<LocalRealmPlayer*>& players) {
        const bool hostile=effect==d.npcEntryDamageEffect||effect==d.npcEntryControlEffect||effect==d.npcEntryLeechEffect||
                           effect==d.npcEntryKnockbackEffect; // 4.1775
        // Spell::EffectSchoolDMG (2.78) and EffectHealthLeech's damage (3.15) on
        // the creature: the health taken is returned.
        const auto dealDamage=[&](uint32_t amount,uint8_t school)->uint32_t{
            tapForVehicleDriver(m,n,players); // 4.1430 a vehicle's entry-selected victims: the driver's
            const auto* def=content->npc(m.entry);
            if(school==1)amount=localArmorReducedDamage(amount,def?def->armor:0,n.level);
            if(npcsCanFight(n,m)&&std::none_of(m.threat.begin(),m.threat.end(),[&](const auto& t){return t.guid==n.guid;}))npcAttackCreature(n,m,players);
            breakNpcControlsOnDamage(m,d.id,&d,true,amount);
            if(&m!=&n)addThreat(m,n.guid,std::max<uint64_t>(1,uint64_t(amount)*1000)); // P14 the any-unit area's caster: its own hit, no threat
            const bool lethal=amount&&amount>=m.health;
            const auto effective=std::min(amount,m.health);
            if(!lethal)m.health-=amount;
            LocalCombatEvent event{0,n.guid,m.guid,d.id,m.mapId,m.instanceId,amount,effective,0,LocalCombatEventKind::SpellDamage,lethal};
            event.schoolMask=school;event.attackType=LocalCombatAttackType::Magic;emitCombatEvent(event,players);
            if(amount&&!lethal)smartFireEvents(m,kLocalSmartEventDamaged,n.guid,players,amount);
            if(lethal)killNpcByNpc(m,n,players);
            return effective;
        };
        if(effect==d.npcEntryDamageEffect) {
            // Spell::EffectWeaponDmg: the caster's weapon roll beside the amount (fixed bonus), armor-reduced as physical.
            if(d.npcEntryKill&&!m.dead&&m.health)setNotice(kLocalNoticeInstakillLog,m.guid,n.guid,d.id,n); // P20 LAN272 SMSG_SPELLINSTAKILLLOG
            uint32_t amount=d.npcEntryKill?m.health:uint32_t(std::max(0,npcEffectAmount(n,d,d.npcEntryDamage)));
            if(d.npcEntryWeapon&&!d.npcEntryKill)if(const auto* def=content->npc(n.entry))amount=uint32_t(std::min<uint64_t>(uint64_t(amount)+npcWeaponRoll(n,*def),1000000u));
            dealDamage(amount,d.npcEntryWeapon?1:d.npcEntryDamageSchool); // 4.1414 INSTAKILL
        } else if(effect==d.npcEntryLeechEffect) {
            // Spell::EffectHealthLeech: the caster is healed by the health
            // taken (no overkill) times the effect multiplier - Warp Splinter's
            // Ancestral Life 34742 (30 of each Sapling, times 200).
            const uint32_t taken=dealDamage(uint32_t(std::max(0,npcEffectAmount(n,d,d.npcEntryLeech))),d.npcEntryLeechSchool);
            if(taken&&!n.dead&&n.health)npcEntryHealCreature(n.guid,n,d,uint32_t(std::min<double>(double(taken)*double(d.npcEntryLeechMultiplier),1e9)),players);
        } else if(effect==d.npcEntryHealEffect) {
            npcEntryHealCreature(n.guid,m,d,uint32_t(std::max(0,npcEffectAmount(n,d,d.npcEntryHeal))),players);
        } else if(effect==d.npcEntryJumpEffect) {
            // F3 round 5 Spell::EffectJump at the entry-selected creature: the caster MoveJumps to its spot (npcMoveJump runs the
            // EFFECT_MOTION_TYPE jump; a creature on a transport or vehicle, or one that is dead, does not jump).
            if(!n.dead&&n.health&&!n.transportEntry&&!n.vehicleId&&!n.escortOwner&&&m!=&n)npcMoveJump(n,m.x,m.y,m.z,npcJumpSpeed(n,d));
        } else if(effect==d.npcEntryThreatEffect) {
            // Spell::EffectThreat: the creature adds the amount of threat for
            // the caster to its own list (Unit::AddThreat). A friend's reference
            // is offline (HostileReference::updateOnlineStatus: CanCreatureAttack
            // fails) and nothing follows; a foe's engages the two.
            if(npcsCanFight(n,m)) {
                if(std::none_of(m.threat.begin(),m.threat.end(),[&](const auto& t){return t.guid==n.guid;}))npcAttackCreature(n,m,players);
                addThreat(m,n.guid,std::max<uint64_t>(1,uint64_t(std::max(0,npcEffectAmount(n,d,d.npcEntryThreat)))*1000));
            }
        } else if(effect==d.npcEntryKnockbackEffect) {
            // Spell::EffectKnockBack on the entry-selected creature (SpellEffects.cpp:4982-5048). P14 an effect whose TargetA or
            // TargetB is a TARGET_CHECK_ENTRY type skips the vehicle / boss / knockback-immunity / giant checks ("Xinef: allow entry
            // specific spells to skip those checks"); the others keep characterKnockback's. Then no rooted one; the IMMUNITY_EFFECT of
            // KNOCK_BACK from its own buff drops the effect before (Unit::IsImmunedToSpellEffect); InterruptNonMeleeSpells; nothing
            // more at speeds of 0.1 or less (Throw Hammer 33822: the interrupt alone); Unit::KnockbackFrom the caster. P14 a creature's
            // MotionMaster::MoveKnockbackFrom returns at a horizontal speed of 0.1 or less, so a negative MiscValue with a vertical
            // speed above 0.1 moves it nowhere (no reversed direction - only a character's SMSG_MOVE_KNOCK_BACK carries the sign).
            // The caster itself (an area of every unit): GetRelativeAngle(its own x, y) + pi, the absolute angle pi (npcSelfKnockback).
            if(m.dead||!m.health)return;
            constexpr uint32_t kCreatureTypeBeast=1,kCreatureTypeGiant=5,kFlagExtraImmunityKnockback=0x40000000u;
            const auto type=localNpcCreatureType(m.entry);
            if(!d.npcEntryKnockbackCheckEntry&&((m.vehicleId&&type!=kCreatureTypeBeast)||localNpcWorldBoss(m.entry)||localNpcDungeonBoss(m.entry)||
               (localNpcMeleeFlags(m.entry)&kFlagExtraImmunityKnockback)||type==kCreatureTypeGiant))return;
            for(const auto& b:m.npcBuffs)if(b.remainingMs||b.indefinite)if(const auto* bd=content->spell(b.spellId);bd&&bd->npcKnockbackImmune)return;
            if(m.npcRooted||localCreatureTemplateRooted(m.entry))return;
            if(m.npcCastingSpellId)npcCancelChannelOrCast(m);
            const float speedZ=float(npcEffectAmount(n,d,d.npcEntryKnockbackZ))/10.f;
            if(hostile&&npcsCanFight(n,m)&&std::none_of(m.threat.begin(),m.threat.end(),[&](const auto& t){return t.guid==n.guid;}))npcAttackCreature(n,m,players);
            if(d.npcEntryKnockbackSpeedXY<=0.1f&&speedZ<=0.1f)return;
            npcKnockbackFrom(m,&m==&n?n.x+1.f:n.x,n.y,d.npcEntryKnockbackSpeedXY,speedZ); // returns at speedXY <= 0.1
        } else if(d.npcEntryAuraOnly&&effect!=d.npcEntryControlEffect&&effect!=d.npcEntryImmunityEffect) {
            // Spell::EffectApplyAura on the entry-selected creature: the buff
            // the spell reads as the caster's own (npcApplyPositive: one buff per
            // spell and caster, refreshed) - the Steamrigger Mechanic's Repair.
            npcApplyPositive(n,m,d,players,effect!=d.npcEntryDirectEffect); // 4.1807 the full heal / mana once, at its first slot
        } else if(effect==d.npcEntryControlEffect||effect==d.npcEntryImmunityEffect) {
            npcEraseBuffs(m,[&](const auto& b){return b.spellId==d.id;});
            LocalNpcBuff b;b.spellId=d.id;b.remainingMs=d.durationMs;b.durationMs=d.durationMs;b.casterGuid=n.guid;
            if(d.npcEntryChannelBound){b.indefinite=true;b.channelBound=true;} // 4.1350 while the caster channels
            if(effect==d.npcEntryControlEffect){b.selfControl=d.npcEntryControl;if(d.npcEntryControl==1){npcCancelChannelOrCast(m);m.npcNextSwingSpellId=0;}}
            else b.schoolImmunity=d.npcEntryImmunity;
            if(m.npcBuffs.size()<kLocalMaxNpcBuffs)m.npcBuffs.push_back(b);
            if(hostile&&npcsCanFight(n,m)&&std::none_of(m.threat.begin(),m.threat.end(),[&](const auto& t){return t.guid==n.guid;}))npcAttackCreature(n,m,players);
        }
    }
    uint64_t npcSpellHitKilledGuid=0; // 4.1378 the creature whose SpellHit follows its death by the same hit
    bool npcEntryHitDummies(LocalRealmNpc& n,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players,unsigned depth,uint64_t centerGuid=0) {
        const auto* list=localNpcEntryHitDummies(d.id);
        if(!list)return false;
        const auto candidate=[&](const LocalRealmNpc& m,const LocalNpcEntryHitDummy& e){
            // P14 an empty entry list with a CONDITION_CREATURE_TYPE filter: any creature of the type.
            // P14 mode 8 (the any-unit area): every creature, the caster too unless bit 8 (SPELL_ATTR1_EXCLUDE_CASTER).
            const bool anyUnit=(e.mode&0xffu)==kLocalEntryHitModeAnyUnit;
            if(anyUnit&&&m==&n&&(e.mode&0x100u))return false;
            if(anyUnit&&(e.mode&0x200u)&&std::find(e.entries.begin(),e.entries.end(),m.entry)!=e.entries.end())return false; // negated entry conditions
            if(!(!m.dead&&m.health&&!m.npcDespawned&&m.mapId==n.mapId&&m.instanceId==n.instanceId&&!m.scriptActorId&&
                 (anyUnit||(e.entries.empty()&&e.creatureType)||std::find(e.entries.begin(),e.entries.end(),m.entry)!=e.entries.end())))return false;
            if(e.creatureType&&localNpcCreatureType(m.entry)!=e.creatureType)return false;
            // P14 CONDITION_RELATION_TO the caster RELATION_OWNED_BY (GetOwnerGUID): a Minion the caster summoned - the runtime's owned
            // summon (npcSummonOwned; NOT kept: a wild summon taking its summoner's faction by SummonProperties flag 0x1000 reads as
            // owned too) - the Spectral Tutor's Spectral Projections (17652).
            if(e.ownedByCaster&&!(m.npcSummoner==n.guid&&m.npcSummonOwned))return false;
            // the implicit-target conditions beside the entry rows (ConditionMgr on the candidate, ConditionTarget 0):
            // the named spawn alone, the aura carried / lacking, the distance to the caster (ConditionTarget 1; NOT reproduced:
            // WorldObject::GetDistance's combat reach - the centres' 3D distance is compared).
            if(!e.spawnGuids.empty()&&std::find(e.spawnGuids.begin(),e.spawnGuids.end(),m.spawnId)==e.spawnGuids.end())return false;
            if(e.auraSpell&&(npcAuraCount(m,e.auraSpell)>0)==(e.auraNegated!=0))return false;
            if(e.aura2Spell&&(npcAuraCount(m,e.aura2Spell)>0)==(e.aura2Negated!=0))return false; // P14F2
            if(e.distYards) {
                const float dist=std::sqrt((m.x-n.x)*(m.x-n.x)+(m.y-n.y)*(m.y-n.y)+(m.z-n.z)*(m.z-n.z)),yards=float(e.distYards);
                const bool ok=e.distCmp==0?std::fabs(dist-yards)<0.01f:e.distCmp==1?dist>yards:e.distCmp==2?dist<yards:e.distCmp==3?dist>=yards:dist<=yards;
                if(!ok)return false;
            }
            return true;};
        std::vector<uint64_t> hits,killed;
        for(const auto& e:*list) {
            if(e.mode==2)continue; // 3.29: a summon destination (npcNearbyEntryDest), no hit
            std::vector<uint64_t> own;
            if(e.mode==kLocalEntryHitModePet) {
                // TARGET_UNIT_PET (Spell::SelectImplicitCasterObjectTargets: GetGuardianPet, no range): the caster's
                // pet; a dead one is skipped by the effect itself (EffectHealthLeech: !unitTarget->IsAlive()).
                if(auto* pet=npcGuardianPetOf(n);pet&&!pet->dead&&pet->health)own.push_back(pet->guid);
            } else if(e.mode==0) {
                const LocalRealmNpc* best=nullptr;float bestDist=e.yards;
                for(const auto& m:npcs){if(!candidate(m,e))continue;const float dist=std::hypot(m.x-n.x,m.y-n.y);if(dist<bestDist){bestDist=dist;best=&m;}}
                if(best)own.push_back(best->guid);
            } else if((e.mode&0xffu)==kLocalEntryHitModeCone) {
                // mode 5: a cone enemy target its implicit-target conditions limit to the entries
                // (Spell::SelectImplicitConeTargets, WorldObjectSpellConeTargetCheck): the named creatures within the radius
                // (2D, as mode 1) in the cone in front of the caster (Position::HasInArc of the mode's degrees), that the
                // caster may fight (TARGET_CHECK_ENEMY; a driven hull: its driver's enemies too).
                const float half=float(e.mode>>8)*3.14159265f/360.f;
                const LocalRealmPlayer* driver=nullptr;
                if(n.vehicleId)for(const auto* p:players)if(p&&p->vehicleGuid==n.guid&&!p->dead&&p->vehicleSeat==n.vehicleControllerSeat){driver=p;break;}
                for(const auto& m:npcs) {
                    if(!candidate(m,e)||std::hypot(m.x-n.x,m.y-n.y)>e.yards||!(npcsCanFight(n,m)||(driver&&npcCanAttack(*driver,m))))continue;
                    float angle=std::atan2(m.y-n.y,m.x-n.x)-n.orientation;
                    while(angle>3.14159265f)angle-=6.2831853f;while(angle<-3.14159265f)angle+=6.2831853f;
                    if(std::fabs(angle)<=half)own.push_back(m.guid);
                }
                if(d.npcMaxTargets&&own.size()>d.npcMaxTargets){std::shuffle(own.begin(),own.end(),meleeRandom);own.resize(d.npcMaxTargets);}
            } else if(e.mode==kLocalEntryHitModeAllyArea||e.mode==kLocalEntryHitModeEnemyArea) {
                // P14 modes 6 / 7 (Spell::SelectImplicitAreaTargets, WorldObjectSpellAreaTargetCheck): the named creatures within the
                // radius of the caster (GetExactDist, a creature caster adds no reach) that pass TARGET_CHECK_ALLY (_IsValidAssistTarget:
                // the caster or a friend) / TARGET_CHECK_ENEMY (_IsValidAttackTarget: one it may fight); MaxAffectedTargets at random.
                const bool ally=e.mode==kLocalEntryHitModeAllyArea;
                for(const auto& m:npcs)if(candidate(m,e)&&distance2(m.x,m.y,m.z,n.x,n.y,n.z)<=e.yards*e.yards&&
                                          (ally?(&m==&n||npcFriendly(n,m)):npcsCanFight(n,m)))own.push_back(m.guid);
                if(d.npcMaxTargets&&own.size()>d.npcMaxTargets){std::shuffle(own.begin(),own.end(),meleeRandom);own.resize(d.npcMaxTargets);}
            } else if((e.mode&0xffu)==kLocalEntryHitModeAnyUnit) {
                // P14 mode 8: the creatures within the radius of the caster by the 2D distance (SearchAreaTargets, TARGET_CHECK_ENTRY),
                // in line of sight (Spell::CheckEffectTarget; SPELL_ATTR2_IGNORE_LINE_OF_SIGHT aside). No MaxAffectedTargets (the generator's).
                // Bit 10: around the spell's TARGET_DEST_DB row instead (npcDestDb; another map's row reaches nobody).
                float cx=n.x,cy=n.y,cz=n.z;
                if(e.mode&0x400u){if(!d.npcDestDb||d.npcDestDbMap!=n.mapId)continue;cx=d.npcDestDbX;cy=d.npcDestDbY;cz=d.npcDestDbZ;}
                for(const auto& m:npcs)if(candidate(m,e)&&std::hypot(m.x-cx,m.y-cy)<=e.yards&&
                                          ((&m==&n&&!(e.mode&0x400u))||d.sourceIgnoreLineOfSight||collision.isInLineOfSight(n.mapId,cx,cy,cz+2,m.x,m.y,m.z+2,false)))own.push_back(m.guid);
            } else {
                // mode 3: TARGET_UNIT_DEST_AREA_ENTRY around the cast's explicit target (its spot the destination).
                float cx=n.x,cy=n.y;
                if(e.mode==3&&centerGuid){if(const auto* c=npc(centerGuid)){cx=c->x;cy=c->y;}else if(const auto* p=player(centerGuid,players)){cx=p->x;cy=p->y;}}
                for(const auto& m:npcs)if(candidate(m,e)&&std::hypot(m.x-cx,m.y-cy)<=e.yards)own.push_back(m.guid);
                // Spell::SelectImplicitAreaTargets: MaxAffectedTargets keeps that many at random (RandomResize) -
                // spell_torch_target_picker's single brazier.
                if(e.mode==1&&d.npcMaxTargets&&own.size()>d.npcMaxTargets){std::shuffle(own.begin(),own.end(),meleeRandom);own.resize(d.npcMaxTargets);}
            }
            // 2.78: the effect's own work on its creatures, then the SpellHit rows.
            for(const auto guid:own)if(auto* m=npc(guid);m&&!m->dead){npcEntryEffect(n,*m,d,uint8_t(e.effect),players);if(auto* after=npc(guid);after&&after->dead)killed.push_back(guid);}
            for(const auto guid:own)if(auto* m=npc(guid);m&&!m->dead&&std::find(hits.begin(),hits.end(),guid)==hits.end())npcHitLinksOnNpc(d,*m,players); // 4.1377
            for(const auto guid:own)if(std::find(hits.begin(),hits.end(),guid)==hits.end())hits.push_back(guid);
        }
        for(const auto guid:hits) {
            const bool killedNow=std::find(killed.begin(),killed.end(),guid)!=killed.end();
            if(auto* m=npc(guid);m&&(!m->dead||killedNow)&&!m->npcDespawned) {
                const uint64_t saved=npcSpellHitKilledGuid;if(killedNow)npcSpellHitKilledGuid=guid;
                smartFireEvents(*m,kLocalSmartEventSpellHit,n.guid,players,d.id,d.schoolMask,depth+1);
                npcSpellHitKilledGuid=saved;
            }
            if(auto* m=npc(guid))creatureAISpellHit(*m,n.guid,d.id,players); // 4.1378 a port's SpellHit (the Skytalon's Explosion)
            if(n.dead)break;
            smartFireEvents(n,kLocalSmartEventSpellHitTarget,guid,players,d.id,d.schoolMask,depth+1);
        }
        return !hits.empty();
    }
    /// Spell::EffectCharge: the creature arrives at melee reach of the target.
    void npcChargeTo(LocalRealmNpc& n,const LocalSpellDefinition& d,float tx,float ty,float tz,uint64_t targetGuid) {
        const float dx=tx-n.x,dy=ty-n.y,len=std::sqrt(dx*dx+dy*dy);
        const float reach=localCreatureCombatReach(content->npc(n.entry))+kLocalDefaultCombatReach;
        // Spell::CheckCast's pre-generated path (PathGenerator, SPELL_FAILED_NOPATH) and EffectCharge's MoveCharge
        // along it, cut at the target's reach (ShortenPathUntilDist). The arrival stays instant (a deviation from before).
        if(pathSampler&&len>reach+0.5f&&!n.transportEntry&&!n.vehicleId) {
            auto path=pathSampler(n.mapId,n.x,n.y,n.z,tx,ty,tz,LocalNavPathOptions{});
            if(path.type&kLocalPathNoPath){LOG_INFO("[LOCAL_NPC_SPELL] charge npc=",n.guid," spell=",d.id," no path");return;}
            if(path.usable()) {
                localShortenPathUntilDist(path.points,{tx,ty,tz},reach);
                const auto& e=path.points.back();
                n.orientation=std::atan2(ty-e.y,tx-e.x);n.x=e.x;n.y=e.y;n.z=e.z;npcPaths.erase(n.guid);
                LOG_INFO("[LOCAL_NPC_SPELL] charge npc=",n.guid," spell=",d.id," target=",targetGuid," path points=",path.points.size());
                return;
            }
        }
        if(len>reach+0.5f){n.x=tx-dx/len*reach;n.y=ty-dy/len*reach;n.z=tz;n.orientation=std::atan2(dy,dx);}
        LOG_INFO("[LOCAL_NPC_SPELL] charge npc=",n.guid," spell=",d.id," target=",targetGuid);
    }
    /// Spell::DoAllEffectOnTarget for every recipient; positive spells land on
    /// the creature itself, its allies or a creature target.
    LocalMeleeOutcome npcSpellEffects(LocalRealmNpc& n,const LocalSpellDefinition& d,uint64_t primaryGuid,const std::vector<LocalRealmPlayer*>& players,
                                     bool reflected,bool missed,uint8_t launchedMelee,unsigned depth) {
        LocalMeleeOutcome outcome=LocalMeleeOutcome::Miss;
        std::vector<uint64_t> triggerTargets;
        // P14 the unit a target-cast list casts at: the primary target - none for kLocalNpcThreatResetSpells, whose list is cast at
        // the unit its area hit (below).
        const uint64_t listCastTarget=d.npcThreatResetOnHit?0:primaryGuid;
        // P14 spell_karazhan_blink (kLocalNpcThreatResetSpells; instance_karazhan.cpp:571-576): the DUMMY's one hit unit - a random
        // enemy character within the area (TARGET_UNIT_SRC_AREA_ENEMY, select_target_count_15_1: one) - resets the caster's threat
        // (ThreatMgr::ResetAllThreat: every entry to zero, the list stays) and is the unit its Blink (the target-cast list) is cast at.
        if(d.npcThreatResetOnHit&&depth==0&&!n.dead&&d.npcAreaRadius>0.f) {
            const float radius=d.npcAreaRadius+kLocalDefaultCombatReach;
            std::vector<LocalRealmPlayer*> near;
            for(auto* p:players)if(p&&!p->dead&&!p->ghost&&p->health&&p->mapId==n.mapId&&p->instanceId==n.instanceId&&
                localPhaseVisible(p->phaseMask,n.requiredPhaseMask,n.excludedPhaseMask)&&npcCanAttack(*p,n)&&
                distance2(p->x,p->y,p->z,n.x,n.y,n.z)<=radius*radius)near.push_back(p);
            if(!near.empty()) {
                for(auto& e:n.threat)e.amount=0;
                auto* target=near[near.size()>1?meleeRoll(uint32_t(near.size()-1)):0];
                for(const uint32_t id:d.npcListCastSpells)if(const auto* cast=id?content->spell(id):nullptr;cast&&npcSpellUsable(cast,1)&&!n.dead&&!target->dead) {
                    LOG_INFO("[LOCAL_NPC_MECHANISM] hit unit cast npc=",n.guid," spell=",d.id," cast=",id," target=",target->guid);
                    emitCombatEvent(localNpcSpellPhase(n,*cast,LocalCombatEventKind::SpellCast,target->guid),players);
                    npcSpellEffects(n,*cast,target->guid,players,false,false,0,depth+1);
                    if(auto* again=npc(n.guid))emitCombatEvent(localNpcSpellPhase(*again,*cast,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
                }
            }
        }
        // F6 spell_morogrim_tidewalker_water_globule_new_target (boss_morogrim_tidewalker.cpp:171-199; kLocalNpcThreatTopSpells): FilterTargets
        // RandomResize(1) - one random enemy character in the area (the row edit's MaxAffectedTargets 1) - and HandleDummy: unless the caster's
        // victim already holds 100000 threat or more, AddThreat(hit unit, 1000000): the globule turns on the picked character.
        if(d.npcThreatTopOnHit&&depth==0&&!n.dead&&!reflected&&!missed&&d.npcAreaRadius>0.f) {
            const float radius=d.npcAreaRadius+kLocalDefaultCombatReach;
            std::vector<LocalRealmPlayer*> near;
            for(auto* p:players)if(p&&!p->dead&&!p->ghost&&p->health&&p->mapId==n.mapId&&p->instanceId==n.instanceId&&
                localPhaseVisible(p->phaseMask,n.requiredPhaseMask,n.excludedPhaseMask)&&npcCanAttack(*p,n)&&
                distance2(p->x,p->y,p->z,n.x,n.y,n.z)<=radius*radius)near.push_back(p);
            if(!near.empty()) {
                auto* target=near[near.size()>1?meleeRoll(uint32_t(near.size()-1)):0];
                uint64_t held=0;
                for(const auto& e:n.threat)if(e.guid==n.targetGuid)held=e.amount;
                if(held<100000u) {
                    LOG_INFO("[LOCAL_NPC_MECHANISM] new target npc=",n.guid," spell=",d.id," target=",target->guid);
                    addThreat(n,target->guid,1000000);
                }
            }
        }
        // P14 F6 the scripts the creature spell runtime ports by spell id (npc_spell_scripts.py RUNTIME_SCRIPTS): the Ember of Al'ar's
        // Ember Blast hurts Al'ar, Free Friend frees the hit unit, Call of the Beast has the hit character taunt the creatures around it.
        if(d.id==kLocalChooseLoc&&!reflected&&!missed&&!n.dead)chooseLocSummon(n,players); // P14 F5 (a periodic tick's cast runs at depth 1)
        if(depth==0&&!reflected&&!missed) {
            if(d.id==kLocalAlarEmberBlast)alarEmberBlast(n,players);
            else if(d.id==kLocalFreeFriend)npcFreeFriend(primaryGuid,players);
            else if(d.id==kLocalShadowyConstruct&&primaryGuid==n.guid)shadowyConstructApply(n,players);
            else if(d.id==kLocalCallOfTheBeast)if(auto* hit=player(primaryGuid,players))callOfTheBeast(*hit,players);
        }
        encounterSpellCredit(n,d.id); // 4.1452 SPELL_ATTR0_CU_ENCOUNTER_REWARD (Spell::finish)
        // F6 spell_destroy_door_seal_aura (violet_hold.cpp): a creature's Destroy Door Seal 58040 (the Veteran Mage Hunter's SmartAI cast at itself)
        // ticks the seal's door health down every 3 s while the aura stands - the instance port's door attackers (a dead or despawned
        // attacker is dropped at the next tick, evDoorSeal). The aura has no end of its own (58040's duration), it ends with the creature.
        if(d.id==58040u&&!reflected&&!missed&&n.mapId==608&&n.instanceId&&!n.dead)violetHoldDoorAttacker(n.instanceId,n.guid,true);
        // P20 spell_forgiveness_dummy_visual (instance_scarlet_monastery.cpp: 28697 Forgiveness, Highlord Mograine's action list
        // 1606200 at the nearest creature): its DUMMY's OnEffectHitTarget plays SPELL_FORGIVENESS_IMPACTKIT 317 at the hit unit
        // and has it KillSelf 500 ms later (m_Events).
        if(d.id==28697u&&!reflected&&!missed)if(auto* hit=npc(primaryGuid);hit&&!hit->dead&&hit->health) {
            setNotice(kLocalNoticeSpellVisual,hit->guid,0,317,*hit);
            if(!hit->npcDiePending){hit->npcDiePending=true;hit->npcDieDelayMs=500;}
            return LocalMeleeOutcome::Hit;
        }
        // 2.90: the caster's own jump, leap or teleport, once per cast (a jump at
        // the launch, whatever the hit rolls).
        // F3 round 5 a direct destination area (npcDirectDest): the point the cast itself picks - beside the caster (Sigrid Iceborn's
        // Frost Breath 61170 in front of her) or at the nearest enemy character (Shadowlord Deathwail's Fel Fireball 38312) - is the
        // centre every destination area, ground effect and summon of the cast reads (npcAreaPoint), once, for this cast alone.
        const bool directPoint=d.npcDirectDest&&!npcAreaPointSet&&!n.dead;
        const struct AreaPointGuard{bool& flag;bool prev;bool active;~AreaPointGuard(){if(active)flag=prev;}} areaPointGuard{npcAreaPointSet,npcAreaPointSet,d.npcMovementArea||directPoint}; // P14y
        if(directPoint) {
            float px,py,pz,po;
            const LocalRealmPlayer* nearestPlayer=d.npcDirectDest==kLocalNpcDestNearestPlayerRandom?npcNearestEnemyPlayer(n,d,players):nullptr;
            npcDestPosition(n,d.npcDirectDest,d.npcDirectDestRadius,nearestPlayer,nullptr,px,py,pz,po,&d);
            npcAreaPointSet=true;npcAreaPointX=px;npcAreaPointY=py;npcAreaPointZ=pz;
        }
        if(d.npcMovement)npcSpellCasterMovement(n,d,primaryGuid,players);
        if(d.npcSelfDispelMechanicMask&&!n.dead)npcSelfDispelMechanics(n,d); // P14 its own auras of the mechanics
        // 3.15: a charge beside an area at the target's position (Surge 34645):
        // the creature arrives at the explicit target first, once per cast.
        if(d.npcCharge&&d.npcTargetShape!=0&&!n.dead&&!localNpcStunned(n)) {
            if(auto* tp=player(primaryGuid,players);tp&&!tp->dead)npcChargeTo(n,d,tp->x,tp->y,tp->z,tp->guid);
            else if(auto* tn=npc(primaryGuid);tn&&!tn->dead)npcChargeTo(n,d,tn->x,tn->y,tn->z,tn->guid);
        }
        // the VO Blocker's aura lands on its character whatever their reaction (TARGET_UNIT_TARGET_ANY).
        if(d.id==kLocalLichKingVoBlocker) {
            if(auto* tp=player(primaryGuid,players);tp&&!tp->dead&&tp->mapId==n.mapId&&tp->instanceId==n.instanceId)lichKingVoBlocker(n,d,*tp);
            return LocalMeleeOutcome::Hit;
        }
        // Spell::EffectTriggerSpell runs at SPELL_EFFECT_HANDLE_LAUNCH(_TARGET), before the hit: a triggered self buff
        // (TARGET_UNIT_CASTER, no custom value) is on the caster when the triggering spell's own hit procs (Bloodthirst 30474's
        // 30475, whose first charge that hit spends). Other triggers keep their place after the hit below.
        bool selfTriggerLaunched=false;
        // P14 not an explicit-target trigger (no implicit target: the caster casts it at the explicit unit - spell_gen_bandage's Recently
        // Bandaged 11196 at the bandaged friend).
        if(d.npcTriggerSpellId&&depth==0&&!n.dead&&!d.npcTriggerHasValue&&!d.npcTriggerAddAura&&!d.npcTriggerExplicit)
            if(const auto* early=content->spell(d.npcTriggerSpellId);npcSpellUsable(early,1)&&early->npcPositive&&early->npcTargetShape==1) {
                emitCombatEvent(localNpcSpellPhase(n,*early,LocalCombatEventKind::SpellCast,n.guid),players);
                npcSpellEffects(n,*early,n.guid,players,false,false,0,depth+1);
                emitCombatEvent(localNpcSpellPhase(n,*early,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
                selfTriggerLaunched=true;
            }
        // P14 a caster trigger of a hostile area around the caster (the generator's caster_trigger_area): Spell::EffectTriggerSpell's
        // SPELL_EFFECT_HANDLE_LAUNCH cast lands before the spell's own targets take their hit (Dreadful Roar 42729 -> 42728's +5 %
        // shadow damage taken ahead of the roar's shadow damage); a FORCE_CAST's (beside self effects alone) likewise.
        bool casterAreaLaunched=false;
        if(d.npcCasterTriggerSpellId&&depth==0&&!n.dead)
            if(const auto* area=content->spell(d.npcCasterTriggerSpellId);npcSpellUsable(area,1)&&!area->npcPositive&&area->npcTargetShape==2) {
                emitCombatEvent(localNpcSpellPhase(n,*area,LocalCombatEventKind::SpellCast,n.guid),players);
                npcSpellEffects(n,*area,n.guid,players,false,false,0,depth+1);
                if(auto* again=npc(n.guid))emitCombatEvent(localNpcSpellPhase(*again,*area,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
                casterAreaLaunched=true;
            }
        // 2.38: the destination-only effects land once per cast (SPELL_EFFECT_HANDLE_HIT).
        if(!reflected) {
            if(d.npcSummonEntry)npcSpellSummon(n,d,primaryGuid,players);
            if(d.npcGroundAura)npcSpellGroundEffect(n,d,primaryGuid,players);
            if(d.npcSummonObjectEntry)npcSpellSummonObject(n,d,primaryGuid,players);
            if(d.npcAreaKillCredit)npcAreaKillCreditAt(n.x,n.y,n.z,n.mapId,n.instanceId,d,players);
            if(d.npcDestAreaKillEffect!=255)npcDestAreaKill(n,d,players); // P16
            // P14 spell_ahn_kahet_swarmer_aura (boss_elder_nadox.cpp:308-336): CountTargets keeps the TARGET_UNIT_SRC_AREA_ALLY list's
            // size - the caster and its living allies within the radius (WorldObjectSpellAreaTargetCheck: the exact distance, no reach
            // for a creature caster) - and HandleDummy gives the caster's Swarm that many stacks (SetStackAmount, the aura cast first
            // when absent). The count never reaches 0 while the caster stands (RemoveAurasDueToSpell is not reached).
            if(d.npcAllyCountAuraId&&!n.dead&&n.health)if(const auto* aura=content->spell(d.npcAllyCountAuraId);npcSpellUsable(aura,1)) {
                uint32_t count=0;for(const auto& o:npcs)if(npcFriendlyCandidate(n,o,d.npcAreaRadius))++count;
                // P14 npcAllyCountRecast (spell_ruby_sanctum_rallying_shout): GetAuraCount equal to the count leaves the aura alone; else
                // RemoveAurasDueToSpell and CastCustomSpell(SPELLVALUE_AURA_STACK) - a fresh aura of that many stacks.
                uint16_t held=0;for(const auto& b:n.npcBuffs)if(b.spellId==aura->id&&(b.remainingMs||b.indefinite))held=uint16_t(held+b.stacks);
                if(d.npcAllyCountRecast&&count){if(held!=count){npcEraseBuffs(n,[&](const auto& b){return b.spellId==aura->id;});
                    npcApplyPositive(n,n,*aura,players,true,1.f,uint16_t(std::min<uint32_t>(count,255u)));}}
                else if(count)npcApplyPositive(n,n,*aura,players,true,1.f,uint16_t(std::min<uint32_t>(count,255u))); // SetStackAmount(uint8)
            }
            // P14 spell_aggro_drones (temple_of_ahnqiraj.cpp:503-519): each hit creature of the entry - the caster's allies within the
            // radius (TARGET_UNIT_SRC_AREA_ALLY) - AttackStart(caster->GetVictim()), as kLocalSmartActionAttackStart engages one: a
            // creature without a target takes the victim (threat, then its own engage); one already fighting keeps its threat pick.
            if(d.npcAllyAttackVictimEntry&&!n.dead&&n.health&&n.targetGuid)for(auto& o:npcs) {
                if(&o==&n||o.entry!=d.npcAllyAttackVictimEntry||o.targetGuid||!npcFriendlyCandidate(n,o,d.npcAreaRadius,false))continue;
                if(auto* victim=player(n.targetGuid,players)){if(!victim->dead&&npcCanAttack(*victim,o)){addThreat(o,victim->guid,1);o.targetGuid=victim->guid;}}
                else if(auto* m=npc(n.targetGuid))npcAttackCreature(o,*m,players);
            }
            // Unit::GetCharmerOrOwner of an ally / pet summon: its character.
            if(d.npcMasterKillCredit&&n.npcSummonOwned)if(auto* master=player(n.npcSummoner,players);master&&!master->dead&&master->mapId==n.mapId&&master->instanceId==n.instanceId)npcKillCredit(*master,d.npcMasterKillCredit);
            if(d.npcMasterHealAmount&&n.npcSummonOwned)if(auto* master=player(n.npcSummoner,players);master&&!master->dead&&master->mapId==n.mapId&&master->instanceId==n.instanceId)npcMasterPeriodicHeal(n,d,*master); // 4.1649
            // Spell::EffectSendEvent: Map::ScriptsStart with the caster as the source (the unit hit, its target).
            if(d.npcSendEventId)startEventScript(d.npcSendEventId,n.guid,d.npcSendEventAtUnit?primaryGuid:0,n.mapId,n.instanceId,players);
        }
        // 2.69: the entry-selected dummies reach their own creatures; a spell
        // landing nothing else has no other unit target (not the caster, not
        // the explicit target).
        const bool entryHits=localNpcEntryHitsAny(d.id);
        const bool entryOnly=entryHits&&d.npcCosmetic&&!d.damage&&!npcSpellHasExtras(d)&&!npcSpellUnitAura(d);
        if(entryHits&&!reflected&&npcEntryHitDummies(n,d,players,depth,primaryGuid))outcome=LocalMeleeOutcome::Hit; // 4.1443 the explicit target
        if((entryOnly||d.npcEntryAuraOnly)&&!reflected) {
            outcome=LocalMeleeOutcome::Hit; // the cast completes with or without a creature there (3.16: the entry auras went with the hits)
            // F3 round 3 the caster's own INSTAKILL beside the entry auras (Spell::EffectInstaKill at TARGET_UNIT_CASTER, Unit::Kill(me, me)): the
            // entry-aura path skips the caster's positive part, so its death is done here (Tainted Elemental's Merge 38044).
            if(d.npcEntryAuraOnly&&d.npcInstakillSelf&&!n.dead){setNotice(kLocalNoticeInstakillLog,n.guid,n.guid,d.id,n);npcKillSelf(n,players);}
        } else if(d.npcPositive) {
            std::vector<LocalRealmNpc*> allies;
            if(d.npcTargetShape==5){const uint8_t maxLevel=localNpcAllyMaxLevel(d.id);for(auto& m:npcs)if(npcFriendlyCandidate(n,m,d.npcAreaRadius+localCreatureCombatReach(content->npc(n.entry)))&&(!maxLevel||m.level<=maxLevel)&&localNpcAllyEntryOk(d.id,m.entry))allies.push_back(&m);} // P14 F5 CONDITION_LEVEL <= maxLevel
            else if(auto* m=npc(primaryGuid);m&&!m->dead){if(!npcsCanFight(n,*m)||d.npcInstakillTarget)allies.push_back(m);} // 4.1083 SPELL_FAILED_BAD_TARGETS at an enemy; 4.1670 TARGET_UNIT_TARGET_ANY's instakill reaches either
            else if(d.npcInstakillTarget&&primaryGuid&&primaryGuid!=n.guid){} // 4.1670 a character target is not carried (the generator's rows name creatures)
            else allies.push_back(&n);
            // a chain heal jumps on from the explicit ally (each jump times the multiplier).
            if(d.npcChainTargets>1&&allies.size()==1)allies=npcChainHealAllies(n,*allies[0],d);
            float chainMultiplier=1.f;
            for(auto* m:allies){npcApplyPositive(n,*m,d,players,false,chainMultiplier);npcHitLinksOnNpc(d,*m,players);
                // P14 Spell::EffectAddComboPoints at the explicit ally (no hostility check, SpellEffects.cpp:4089-4102): the
                // caster's points on it (Revivify 57090), given as the hostile branch gives them.
                if(d.npcComboPoints&&!n.dead)npcAddComboPoints(n,m->guid,d.npcComboPoints);if(d.npcInterveneRedirectPct)npcIntervene(n,*m,d);chainMultiplier*=d.npcChainTargets>1?d.npcChainMultiplier:1.f;outcome=LocalMeleeOutcome::Hit;
                // SmartAI::SpellHitTarget for every unit the spell reached.
                smartFireEvents(n,kLocalSmartEventSpellHitTarget,m->guid,players,d.id,d.schoolMask,depth+1);
                creatureAISpellHitTarget(n,m->guid,d.id,players);} // 3.25 a port's SpellHitTarget on a creature (itself included)
        } else if(reflected) {
            // A reflected spell deals only its direct part to the creature; the
            // reflector need not be present or alive any more.
            outcome=npcSpellReflectedHit(n,d,players,primaryGuid);
        } else {
            auto* primary=player(primaryGuid,players);
            // a single-target spell at an owned creature lands on it alone.
            if(!primary&&d.npcTargetShape==0&&!d.npcChainTargets)if(auto* v=pet(primaryGuid);v&&!v->dead) {
                outcome=npcSpellOnPet(n,d,*v,players);
                smartFireEvents(n,kLocalSmartEventSpellHitTarget,v->guid,players,d.id,d.schoolMask,depth+1);
                return outcome;
            }
            // P14 F7r5 a periodic trigger aura at a creature victim (localCreatureTickHitCast: Grip of the Scourge 60212 at the Fallen Hero's Spirit): the
            // aura's first tick (HandlePeriodicTriggerSpellAuraTick) casts the trigger at the victim - which hears it as a SPELLHIT of that spell from the caster.
            // GERATEN: one tick only, at the first amplitude (npcPeriodicTriggerIntervalMs); the aura holds no other effect for the realm.
            if(!primary&&d.npcTargetShape==0&&d.npcPeriodicTriggerSpellId&&localCreatureTickHitCast(d.id))
                if(auto* m=npc(primaryGuid);m&&m!=&n&&!m->dead&&m->health&&npcsCanFight(n,*m)) {
                    const uint64_t casterGuid=n.guid,victimGuid=m->guid;const uint32_t trigger=d.npcPeriodicTriggerSpellId,school=d.schoolMask;
                    creatureTimedEvent(victimGuid,std::max<uint32_t>(1u,d.npcPeriodicTriggerIntervalMs),[casterGuid,trigger,school](Impl& g,LocalRealmNpc& hit,const std::vector<LocalRealmPlayer*>& all){
                        g.smartFireEvents(hit,kLocalSmartEventSpellHit,casterGuid,all,trigger,school);});
                    LOG_INFO("[LOCAL_NPC_SPELL] creature tick hit npc=",n.guid," spell=",d.id," target=",victimGuid," trigger=",trigger);
                    smartFireEvents(n,kLocalSmartEventSpellHitTarget,victimGuid,players,d.id,d.schoolMask,depth+1);
                    return LocalMeleeOutcome::Hit;
                }
            // P14 F7r5 a friendly aura at another creature through TARGET_UNIT_TARGET_ANY (localNpcCreatureBuffCast: the generator's CREATURE_BUFF_CASTS -
            // Avenging Rage 46305, Rain of Darkness 52149): SpellInfo::CheckExplicitTarget asks no hostility of it, the creature takes the aura as an ally's buff.
            // GERATEN: npcApplyPositive carries the aura's decoded fields (damage / haste percentage, stun, trigger object); the rain object of 52152 is not drawn separately.
            if(!primary&&d.npcTargetShape==0&&!d.npcChainTargets&&localNpcCreatureBuffCast(d.id))
                if(auto* m=npc(primaryGuid);m&&!m->dead&&m->health&&!npcsCanFight(n,*m)) {
                    const uint64_t buffedGuid=m->guid;
                    npcApplyPositive(n,*m,d,players,true);
                    LOG_INFO("[LOCAL_NPC_SPELL] creature buff npc=",n.guid," spell=",d.id," target=",buffedGuid);
                    smartFireEvents(n,kLocalSmartEventSpellHitTarget,buffedGuid,players,d.id,d.schoolMask,depth+1);
                    return LocalMeleeOutcome::Hit;
                }
            // F7 Spell::EffectPullTowards at a creature target (Magnetic Pull 28337 at the Razaani Light Orbs): TARGET_UNIT_TARGET_ANY asks
            // no hostility of the unit (SpellInfo::CheckExplicitTarget needs TARGET_FLAG_UNIT_ENEMY for it), no hit roll runs for a spell
            // of this one effect - the creature MoveJumps to the caster (1 yd up) at MiscValue / 10 yd/s, the arc npcMoveJump runs.
            // GERATEN: the jump's apex (speedZ = distance / speedXY x gravity / 2 in AC) is not drawn - the creature runs the straight
            // EFFECT_MOTION_TYPE line npcMoveJump has for every creature jump.
            if(!primary&&d.npcPullSpeedXY>0&&d.npcTargetShape==0&&!d.npcChainTargets&&!d.damage&&!d.npcWeaponEffect&&!d.npcWeaponPercent&&!d.periodicDamage&&!d.npcPlayerControl)
                if(auto* m=npc(primaryGuid);m&&m!=&n&&!m->dead&&!m->npcDespawned) {
                    const uint64_t victimGuid=m->guid;
                    npcMoveJump(*m,n.x,n.y,n.z+1.f,std::min(1000.f,d.npcPullSpeedXY));
                    LOG_INFO("[LOCAL_NPC_SPELL] pull npc=",n.guid," spell=",d.id," target=",victimGuid," xy=",d.npcPullSpeedXY);
                    smartFireEvents(n,kLocalSmartEventSpellHitTarget,victimGuid,players,d.id,d.schoolMask,depth+1);
                    return LocalMeleeOutcome::Hit;
                }
            // Scourge Strike: Spell::EffectInstaKill of the hostile creature (its whole health, by the caster).
            if(!primary&&d.npcInstakillCreature)if(auto* m=npc(primaryGuid);m&&m!=&n&&!m->dead&&m->health&&npcsCanFight(n,*m)) {
                const uint64_t victimGuid=m->guid;
                setNotice(kLocalNoticeInstakillLog,victimGuid,n.guid,d.id,n); // P20 LAN272 SMSG_SPELLINSTAKILLLOG
                damageNpcByNpc(*m,n,m->health,LocalMeleeOutcome::Hit,players,d.id,d.schoolMask);
                smartFireEvents(n,kLocalSmartEventSpellHitTarget,victimGuid,players,d.id,d.schoolMask,depth+1);
                return LocalMeleeOutcome::Hit;
            }
            // Spell::DoAllEffectOnTarget on a hostile creature (SMART_ACTION_ATTACK_START
            // fights, a ported ally): 4.1496 through npcHostileSpellOnNpc - the hit roll, the direct and
            // weapon damage, the damage-over-time, the stun / root / silence and the slow.
            // the creature victim's hit then falls through to the caster part (npcSelfDamage, npcCasterPartSpellId) and
            // the trigger effects below (Spell::HandleEffects runs every effect of the spell; EffectTriggerSpell at the unit
            // the spell reached - the creature victim joins triggerTargets as a character recipient does). A spell whose only
            // hostile effect is its trigger rolls its hit at the creature too (Spell::DoAllEffectOnTarget's one roll).
            bool npcVictimHit=false;
            if(!primary&&d.npcTargetShape==0&&!d.npcChainTargets&&(d.damage||d.npcWeaponEffect||d.npcWeaponPercent||d.periodicDamage||
               d.npcPlayerControl||d.npcSlowPercent||d.npcPctMaxHealthDamage||d.npcLeaveHealthPct||(d.npcTriggerSpellId&&!d.npcTriggerExplicit)))
                if(auto* m=npc(primaryGuid);m&&m!=&n&&!m->dead&&npcsCanFight(n,*m)) {
                    const uint64_t victimGuid=m->guid;
                    const auto o=npcHostileSpellOnNpc(n,d,*m,players);
                    if(!localOutcomeNullifiesDamage(o)){smartFireEvents(n,kLocalSmartEventSpellHitTarget,victimGuid,players,d.id,d.schoolMask,depth+1);triggerTargets.push_back(victimGuid);
                        // P14 Spell::EffectAddComboPoints at a creature victim as at a character (Unit::AddComboPoints): a driven
                        // Wyrmrest Skytalon's Flame Spike (56091) at Malygos gives the points its finishers spend.
                        if(d.npcComboPoints&&!n.dead)npcAddComboPoints(n,victimGuid,d.npcComboPoints);}
                    outcome=o;npcVictimHit=true;
                }
            if(!npcVictimHit) {
            auto recipients=npcSpellRecipients(n,d,primary,players,primaryGuid);
            // the chain targets after the first take the chained effects alone.
            const auto* chainPart=d.npcChainPartSpellId?content->spell(d.npcChainPartSpellId):nullptr;
            // SPELL_ATTR0_CU_SHARE_DAMAGE: the damage divided among the units hit (the characters the area reaches).
            float multiplier=d.npcShareDamage&&!recipients.empty()?1.f/float(recipients.size()):1.f;
            const uint64_t savedVictim=npcAuraVictimGuid;npcAuraVictimGuid=primaryGuid; // 4.1094
            struct RestoreVictim{uint64_t& at;uint64_t v;~RestoreVictim(){at=v;}} restoreVictim{npcAuraVictimGuid,savedVictim};
            for(size_t k=0;k<recipients.size();++k) {
                auto* p=recipients[k];
                const bool first=k==0;
                const auto o=npcSpellEffectsOn(n,first||!chainPart?d:*chainPart,*p,players,first&&reflected,first&&missed,first?launchedMelee:0,multiplier);
                if(first)outcome=o;else if(o==LocalMeleeOutcome::Hit&&(outcome==LocalMeleeOutcome::Miss||outcome==LocalMeleeOutcome::Resist))outcome=o;
                // Spell::DoAllEffectOnTarget ran for this unit: the trigger
                // effect fires at it (a missed unit sees no effect at all), and
                // SmartAI::SpellHitTarget runs (the SPELLHIT_TARGET rows).
                if(o!=LocalMeleeOutcome::Miss&&o!=LocalMeleeOutcome::Resist&&o!=LocalMeleeOutcome::Immune&&o!=LocalMeleeOutcome::Dodge&&o!=LocalMeleeOutcome::Parry) {
                    triggerTargets.push_back(p->guid);
                    smartFireEvents(n,kLocalSmartEventSpellHitTarget,p->guid,players,d.id,d.schoolMask,depth+1);
                }
                if(d.npcChainTargets>1)multiplier*=d.npcChainMultiplier;
                if(n.dead&&!npcDeadCasterCast)break; // P14 a death cast reaches every unit of its area
            }
            // spell_gahzranka_slam: OnObjectAreaTargetSelect notes whether the area selected fewer units than the caster's
            // threat list holds (ThreatMgr::GetThreatListSize); then each unit the knockback hits loses all its threat
            // (ModifyThreatByPercent -100). The selected units are the characters the area reached (pets are not counted).
            if(d.npcThreatWipeFew&&!n.dead) {
                const size_t listed=size_t(std::count_if(n.threat.begin(),n.threat.end(),[](const auto& e){return e.guid!=0;}));
                if(recipients.size()<listed)for(const uint64_t hit:triggerTargets)modifyThreatPct(n,hit,-100);
            }
            // Spell::SelectImplicitAreaTargets reaches every enemy unit in
            // the area, the owned creatures of hostile characters too.
            if(d.npcTargetShape!=0&&!n.dead&&npcSpellHasPlayerEffect(d)&&!d.npcUtility)
                for(const auto guid:npcSpellPetRecipients(n,d,primary,primaryGuid,players))if(auto* v=pet(guid)) {
                    const auto o=npcSpellOnPet(n,d,*v,players,1.f,true); // 4.1900 an area target: CalculateAOEDamageReduction
                    if(o==LocalMeleeOutcome::Hit){smartFireEvents(n,kLocalSmartEventSpellHitTarget,guid,players,d.id,d.schoolMask,depth+1);
                        if(recipients.empty())outcome=o;}
                    if(n.dead)break;
                }
            // Spell::SelectImplicitAreaTargets reaches hostile creatures too: the creatures the caster fights
            // (npcAreaCreatureVictims; see local_npc_vs_npc_spells.inc for the deviation).
            if(d.npcTargetShape!=0&&!n.dead&&npcSpellHasPlayerEffect(d)&&!d.npcUtility)
                for(const auto guid:npcAreaCreatureVictims(n,d,primaryGuid,players))if(auto* m=npc(guid)) {
                    const auto o=npcHostileSpellOnNpc(n,d,*m,players,multiplier);
                    if(!localOutcomeNullifiesDamage(o)){smartFireEvents(n,kLocalSmartEventSpellHitTarget,guid,players,d.id,d.schoolMask,depth+1);
                        triggerTargets.push_back(guid);} // 4.1509 the trigger at each creature the area reached
                    if(n.dead)break;
                }
            if(recipients.empty()&&(d.npcTargetShape!=0||!npcSpellHasPlayerEffect(d)))outcome=LocalMeleeOutcome::Hit; // an empty area still casts
            // 2.41: a cosmetic spell at a creature target lands nothing and hits
            // (the channelled visual holds; SmartAI::SpellHitTarget runs there).
            if(recipients.empty()&&!primary&&d.npcCosmetic&&!d.damage&&!npcSpellHasExtras(d)&&!npcSpellUnitAura(d))
                if(auto* m=npc(primaryGuid);m&&!m->dead){outcome=LocalMeleeOutcome::Hit;smartFireEvents(n,kLocalSmartEventSpellHitTarget,m->guid,players,d.id,d.schoolMask,depth+1);}
            } // !npcVictimHit
        }
        // 2.65: the caster part lands on the caster itself with the hit (its
        // own target: never missed or reflected).
        // Spell::EffectSchoolDMG at TARGET_UNIT_CASTER: the caster's own hit, never missed.
        if(d.npcSelfDamage.set&&!n.dead)npcTakeOwnSpellDamage(n,d,players);
        if(d.npcSelfKnockbackEffect!=255&&!n.dead)npcSelfKnockback(n,d); // P14 the conditionless TARGET_UNIT_NEARBY_ENTRY's knockback
        // P14 npcAfterCastSelfPct (spell_mt_phoenix_burn's AfterCast): Unit::DealDamage(caster, caster, pct of its maximum health) -
        // no school, no combat log; SmartAI::DamageTaken's invincibility floor (SET_INVINCIBILITY_HP_LEVEL) holds, a lethal one is the
        // creature's own kill.
        if(d.npcAfterCastSelfPct&&!n.dead&&n.health) {
            // SmartAI::DamageTaken: the DAMAGED rows hear the whole amount, then `damage >= GetHealth() - level` (uint32) clamps it.
            uint32_t amount=uint32_t(uint64_t(n.maxHealth)*d.npcAfterCastSelfPct/100);
            smartFireEvents(n,kLocalSmartEventDamaged,n.guid,players,amount);
            if(n.npcInvincibleHp&&!n.dead&&amount>=uint32_t(n.health-n.npcInvincibleHp))amount=uint32_t(n.health-n.npcInvincibleHp);
            if(!n.dead&&amount&&amount>=n.health)killNpcByNpc(n,n,players);
            else if(!n.dead)n.health-=amount;
        }
        if(d.npcCasterPartSpellId&&!n.dead)if(const auto* part=content->spell(d.npcCasterPartSpellId)) {
            // an ally-area part (TARGET_UNIT_SRC_AREA_ALLY): every ally in its radius, the caster included.
            if(part->npcTargetShape==5) {
                const float reach=part->npcAreaRadius+localCreatureCombatReach(content->npc(n.entry));
                std::vector<LocalRealmNpc*> allies;
                for(auto& m:npcs)if(npcFriendlyCandidate(n,m,reach))allies.push_back(&m);
                for(auto* m:allies)npcApplyPositive(n,*m,*part,players);
            } else npcApplyPositive(n,n,*part,players);
        }
        // Spell::EffectTriggerSpell at TARGET_UNIT_CASTER beside effects of another shape: the creature casts the
        // triggered spell on itself, triggered (no cast time, no cost), once per cast and whatever the hit reached - its own
        // disarm after a cleave (36099), its own death after the blast around it (53278).
        if(d.npcCasterTriggerSpellId&&depth==0&&!n.dead&&!casterAreaLaunched)
            if(const auto* cast=content->spell(d.npcCasterTriggerSpellId);npcSpellUsable(cast,1)) {
                emitCombatEvent(localNpcSpellPhase(n,*cast,LocalCombatEventKind::SpellCast,n.guid),players);
                npcSpellEffects(n,*cast,n.guid,players,false,false,0,depth+1);
                if(auto* again=npc(n.guid))emitCombatEvent(localNpcSpellPhase(*again,*cast,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
            }
        // Spell::EffectTriggerMissileSpell at TARGET_DEST_TARGET_ENEMY: the
        // triggered area spell at the explicit target's position, once.
        // or at a point beside the caster (npcDestTriggerDest): the area centred on that point (npcAreaPoint).
        if(d.npcDestTriggerSpellId&&d.npcDestTriggerDest&&depth<=1&&!n.dead&&!reflected) // 4.1785 a periodic tick's cast too (depth 1)
            if(const auto* triggered=content->spell(d.npcDestTriggerSpellId);npcSpellUsable(triggered,depth+1)&&(triggered->npcTargetShape==6||(triggered->npcSummonEntry&&triggered->npcSummonDest==kLocalNpcDestTarget))) { // F3 or a summon at the point (POINT_SUMMON_TRIGGERS)
                float px,py,pz,po;
                // P14 the nearest enemy player in the spell's range (SelectImplicitNearbyTargets) for its point.
                const LocalRealmPlayer* nearestPlayer=d.npcDestTriggerDest==kLocalNpcDestNearestPlayerRandom?npcNearestEnemyPlayer(n,d,players):nullptr;
                // F3 the target-relative dests (DEST_TARGET_RANDOM: Skyguard Flare 40655) read the explicit target's spot.
                if(localNpcDestTargetRelative(d.npcDestTriggerDest))npcDestPosition(n,d.npcDestTriggerDest,d.npcDestTriggerRadius,player(primaryGuid,players),npc(primaryGuid),px,py,pz,po,&d);
                else npcDestPosition(n,d.npcDestTriggerDest,d.npcDestTriggerRadius,nearestPlayer,nullptr,px,py,pz,po,&d);
                const uint64_t casterGuid=n.guid;
                emitCombatEvent(localNpcSpellPhase(n,*triggered,LocalCombatEventKind::SpellCast,casterGuid),players);
                npcAreaPointSet=true;npcAreaPointX=px;npcAreaPointY=py;npcAreaPointZ=pz;
                npcSpellEffects(n,*triggered,casterGuid,players,false,false,0,depth+1);
                npcAreaPointSet=false;
                if(auto* again=npc(casterGuid))emitCombatEvent(localNpcSpellPhase(*again,*triggered,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
            }
        for(const uint32_t destTriggerId:{d.npcDestTriggerSpellId,d.npcDestTriggerSpellId2}) // F3 round 5 the second missile too (Infernal 33240)
        if(destTriggerId&&!d.npcDestTriggerDest&&depth==0&&!n.dead&&!reflected)
            if(const auto* triggered=content->spell(destTriggerId);npcSpellUsable(triggered,1)&&triggered->npcTargetShape==6&&(player(primaryGuid,players)||npc(primaryGuid))) {
                emitCombatEvent(localNpcSpellPhase(n,*triggered,LocalCombatEventKind::SpellCast,primaryGuid),players);
                npcSpellEffects(n,*triggered,primaryGuid,players,false,false,0,depth+1);
                emitCombatEvent(localNpcSpellPhase(n,*triggered,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
            }
        // Spell::EffectTriggerSpell: cast by the creature at every unit the
        // triggering spell reached (a positive spell: at its own target),
        // fully triggered (no cast time, no cost), never recursively.
        if(d.npcTriggerSpellId&&depth==0&&!n.dead&&!selfTriggerLaunched) { // 4.1727 not twice
            if(const auto* original=content->spell(d.npcTriggerSpellId);npcSpellUsable(original,1)) {
                // CastCustomSpell with the triggering effect's value: the
                // triggered spell's direct damage is that value (Death Coil).
                std::optional<LocalSpellDefinition> custom;
                // P14 a TRIGGER_SPELL_WITH_VALUE's value rolled per cast (Spell::CalculateDamage of the effect: BasePoints + 1..DieSides).
                if(d.npcTriggerHasValue){custom=*original;const int32_t rolled=d.npcTriggerValue+(d.npcTriggerValueHigh>d.npcTriggerValue?int32_t(meleeRoll(uint32_t(d.npcTriggerValueHigh-d.npcTriggerValue))):0);
                    const uint32_t value=uint32_t(std::max(0,rolled));
                    if(d.npcTriggerGroundValue){custom->periodicDamage=custom->periodicDamageMax=value;custom->periodicDamagePerLevel=0.f;custom->npcGroundValueSet=true;} // P14 F2r6 a ground periodic damage takes the value per tick
                    else{custom->damageMax=value+(original->damageMax>original->damage?original->damageMax-original->damage:0u);custom->damage=value;}}
                const auto* triggered=custom?&*custom:original;
                if(d.npcPositive||reflected||d.npcTriggerExplicit)triggerTargets.assign(1,primaryGuid); // 3.11: an explicit-target trigger fires once
                for(const auto guid:triggerTargets) {
                    auto* target=player(guid,players);
                    // 3.12: a unit carrying the excepted aura is skipped (Shadow Flame's cloak check).
                    if(d.npcTriggerUnlessAura&&target&&playerCarriesAura(*target,d.npcTriggerUnlessAura))continue;
                    emitCombatEvent(localNpcSpellPhase(n,*triggered,LocalCombatEventKind::SpellCast,guid),players);
                    bool tMissed=false,tReflected=false;uint8_t tMelee=0;
                    // 3.12: Unit::AddAura rolls nothing.
                    if(target&&triggered->npcTargetShape==0&&!triggered->npcPositive&&!d.npcTriggerAddAura) {
                        tReflected=(triggered->sourceDamageClass<=1)&&triggered->damage&&npcSpellReflects(n,*target,*triggered,players);
                        tMissed=triggered->sourceDamageClass==1&&!tReflected&&npcSpellMisses(n,*target,*triggered);
                        tMelee=triggered->sourceDamageClass>=2?uint8_t(uint8_t(npcRollMeleeSpell(n,*target,*triggered))+1):0;
                    }
                    const auto o=npcSpellEffects(n,*triggered,guid,players,tReflected,tMissed,tMelee,depth+1);
                    emitCombatEvent(localNpcSpellPhase(n,*triggered,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
                    (void)o;
                    if(n.dead)break;
                }
            }
        }
        // a self-cast list script (kLocalNpcSelfCastLists): the caster casts the listed spells at itself, triggered -
        // all in order, or count random picks that may repeat (Kormok's bone minions and mages, Ragnaros' Sons of Flame and
        // Lava Burst traps).
        // P14 or one cast of the first spell per unit the spell reached (OnEffectHitTarget: spell_azjol_drain_power).
        if(d.npcSelfCastPerHit&&depth==0&&!n.dead&&d.npcSelfCastSpells[0]) {
            std::vector<uint64_t> reached=triggerTargets;std::sort(reached.begin(),reached.end());reached.erase(std::unique(reached.begin(),reached.end()),reached.end());
            if(const auto* cast=content->spell(d.npcSelfCastSpells[0]);npcSpellUsable(cast,1))
                for(size_t i=0;i<reached.size()&&!n.dead;++i) {
                    emitCombatEvent(localNpcSpellPhase(n,*cast,LocalCombatEventKind::SpellCast,n.guid),players);
                    npcSpellEffects(n,*cast,n.guid,players,false,false,0,depth+1);
                    if(auto* again=npc(n.guid))emitCombatEvent(localNpcSpellPhase(*again,*cast,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
                }
            LOG_INFO("[LOCAL_NPC_MECHANISM] per-hit self cast npc=",n.guid," spell=",d.id," cast=",d.npcSelfCastSpells[0]," hits=",reached.size());
        }
        if(d.npcSelfCastCount&&depth==0&&!n.dead) {
            size_t listed=0;while(listed<d.npcSelfCastSpells.size()&&d.npcSelfCastSpells[listed])++listed;
            // P14 the earlier picks go first (kLocalNpcSelfCastReplace: spell_gen_elemental_shield).
            if(localNpcSelfCastReplaces(d.id))std::erase_if(n.npcBuffs,[&](const LocalNpcBuff& b){
                return std::find(d.npcSelfCastSpells.begin(),d.npcSelfCastSpells.begin()+listed,b.spellId)!=d.npcSelfCastSpells.begin()+listed;});
            for(uint8_t i=0;i<d.npcSelfCastCount&&listed&&!n.dead;++i) {
                const uint32_t id=d.npcSelfCastCount>=listed?d.npcSelfCastSpells[i%listed]:d.npcSelfCastSpells[listed>1?meleeRoll(uint32_t(listed-1)):0];
                const auto* cast=content->spell(id);if(!npcSpellUsable(cast,1))continue;
                LOG_INFO("[LOCAL_NPC_MECHANISM] self cast npc=",n.guid," spell=",d.id," cast=",id);
                emitCombatEvent(localNpcSpellPhase(n,*cast,LocalCombatEventKind::SpellCast,n.guid),players);
                npcSpellEffects(n,*cast,n.guid,players,false,false,0,depth+1);
                if(auto* again=npc(n.guid))emitCombatEvent(localNpcSpellPhase(*again,*cast,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
            }
        }
        // a target-cast list script (kLocalNpcTargetCastLists: spell_voodoo, spell_cataclysm_breath,
        // spell_winter_veil_mistletoe): after the spell the caster casts count picks at the explicit unit - a character - each
        // its own hit roll; a pick the runtime has no definition for, or one read as the creature's own buff, casts nothing.
        if(d.npcListCastMode==1&&d.npcListCastCount&&depth==0&&!n.dead)
            if(auto* target=player(listCastTarget,players);target&&!target->dead&&target->health) {
                size_t listed=0;while(listed<d.npcListCastSpells.size()&&d.npcListCastSpells[listed])++listed;
                for(uint8_t i=0;i<d.npcListCastCount&&listed&&!n.dead&&!target->dead;++i) {
                    const uint32_t id=d.npcListCastSpells[listed>1?meleeRoll(uint32_t(listed-1)):0];
                    const auto* cast=content->spell(id);
                    if(!npcSpellUsable(cast,1)||cast->npcTargetShape==1)continue;
                    bool tMissed=false,tReflected=false;uint8_t tMelee=0;
                    if(cast->npcTargetShape==0&&!cast->npcPositive) {
                        tReflected=(cast->sourceDamageClass<=1)&&cast->damage&&npcSpellReflects(n,*target,*cast,players);
                        tMissed=cast->sourceDamageClass==1&&!tReflected&&npcSpellMisses(n,*target,*cast);
                        tMelee=cast->sourceDamageClass>=2?uint8_t(uint8_t(npcRollMeleeSpell(n,*target,*cast))+1):0;
                    }
                    LOG_INFO("[LOCAL_NPC_MECHANISM] target list cast npc=",n.guid," spell=",d.id," cast=",id," target=",target->guid);
                    emitCombatEvent(localNpcSpellPhase(n,*cast,LocalCombatEventKind::SpellCast,target->guid),players);
                    npcSpellEffects(n,*cast,target->guid,players,tReflected,tMissed,tMelee,depth+1);
                    if(auto* again=npc(n.guid))emitCombatEvent(localNpcSpellPhase(*again,*cast,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
                }
            }
        // the second self trigger of a summon-only spell (Summon Frost
        // Spectres' 12671), after the first: Spell::HandleEffects runs the
        // effects in their order, each triggered cast at once.
        if(d.npcTriggerSpellId2&&depth==0&&!n.dead)
            if(const auto* triggered=content->spell(d.npcTriggerSpellId2);npcSpellUsable(triggered,1)) {
                emitCombatEvent(localNpcSpellPhase(n,*triggered,LocalCombatEventKind::SpellCast,primaryGuid),players);
                // 4.1450 / 4.1454 a second trigger at the victim rolls its own hit, as the first (Stormstrike's off-hand strike).
                bool tMissed=false,tReflected=false;uint8_t tMelee=0;
                if(auto* target=(d.npcTriggerExplicit||d.npcTrigger2AtTarget)?player(primaryGuid,players):nullptr;target&&triggered->npcTargetShape==0&&!triggered->npcPositive) {
                    tReflected=(triggered->sourceDamageClass<=1)&&triggered->damage&&npcSpellReflects(n,*target,*triggered,players);
                    tMissed=triggered->sourceDamageClass==1&&!tReflected&&npcSpellMisses(n,*target,*triggered);
                    tMelee=triggered->sourceDamageClass>=2?uint8_t(uint8_t(npcRollMeleeSpell(n,*target,*triggered))+1):0;
                }
                npcSpellEffects(n,*triggered,primaryGuid,players,tReflected,tMissed,tMelee,depth+1);
                emitCombatEvent(localNpcSpellPhase(n,*triggered,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
            }
        if(d.npcTriggerSpellId3&&depth==0&&!n.dead)
            if(const auto* triggered=content->spell(d.npcTriggerSpellId3);npcSpellUsable(triggered,1)) {
                emitCombatEvent(localNpcSpellPhase(n,*triggered,LocalCombatEventKind::SpellCast,primaryGuid),players);
                // 4.1450 / 4.1454 a second trigger at the victim rolls its own hit, as the first (Stormstrike's off-hand strike).
                bool tMissed=false,tReflected=false;uint8_t tMelee=0;
                if(auto* target=(d.npcTriggerExplicit||d.npcTrigger2AtTarget)?player(primaryGuid,players):nullptr;target&&triggered->npcTargetShape==0&&!triggered->npcPositive) {
                    tReflected=(triggered->sourceDamageClass<=1)&&triggered->damage&&npcSpellReflects(n,*target,*triggered,players);
                    tMissed=triggered->sourceDamageClass==1&&!tReflected&&npcSpellMisses(n,*target,*triggered);
                    tMelee=triggered->sourceDamageClass>=2?uint8_t(uint8_t(npcRollMeleeSpell(n,*target,*triggered))+1):0;
                }
                npcSpellEffects(n,*triggered,primaryGuid,players,tReflected,tMissed,tMelee,depth+1);
                emitCombatEvent(localNpcSpellPhase(n,*triggered,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
            }
        return outcome;
    }
    /// A positive creature spell on a creature: heal (Spell::EffectHeal with
    /// the target's MOD_HEALING_PCT), HEAL_PCT / HEAL_MAX_HEALTH, ENERGIZE(_PCT),
    /// ADD_EXTRA_ATTACKS, and the buff auras (one buff per spell and caster,
    /// refreshed to the full duration, x stacks). `auraOnly` is Unit::AddAura
    /// (SMART_ACTION_ADD_AURA): the aura part alone.
    /// 4.1141 Spell::SearchChainTargets for a chain heal (TARGET_UNIT_TARGET_CHAINHEAL_ALLY): from the
    /// explicit ally, each jump to the friendly creature with the largest health deficit within the jump
    /// radius of the last one (10 yd, spell_jump_distance overrides; a magic chain searches chainTargets
    /// times as far), in line of sight.
    std::vector<LocalRealmNpc*> npcChainHealAllies(LocalRealmNpc& n,LocalRealmNpc& primary,const LocalSpellDefinition& d) {
        std::vector<LocalRealmNpc*> out{&primary};
        const float jump=d.npcJumpDistance>0?d.npcJumpDistance:(d.sourceDamageClass==3?7.5f:10.f);
        const bool far=d.sourceDamageClass==0||d.sourceDamageClass==1||(d.effectMask&0x80);
        const uint32_t jumps=d.npcChainTargets>1?d.npcChainTargets-1u:0u;
        const float search=far?jump*float(jumps):jump;
        std::vector<LocalRealmNpc*> pool;
        for(auto& m:npcs)if(&m!=&primary&&npcFriendlyCandidate(n,m,1e9f)&&distance2(m.x,m.y,m.z,primary.x,primary.y,primary.z)<=search*search)pool.push_back(&m);
        const LocalRealmNpc* source=&primary;
        for(uint32_t j=0;j<jumps&&!pool.empty();++j) {
            size_t best=pool.size();uint32_t bestDeficit=0;
            for(size_t k=0;k<pool.size();++k) {
                const auto* m=pool[k];const uint32_t deficit=m->maxHealth>m->health?m->maxHealth-m->health:0u;
                if((best==pool.size()||deficit>bestDeficit)&&distance2(m->x,m->y,m->z,source->x,source->y,source->z)<=jump*jump&&
                   collision.isInLineOfSight(m->mapId,source->x,source->y,source->z+2,m->x,m->y,m->z+2,false)){best=k;bestDeficit=deficit;}
            }
            if(best==pool.size())break;
            out.push_back(pool[best]);source=pool[best];pool.erase(pool.begin()+long(best));
        }
        return out;
    }
    void npcApplyPositive(LocalRealmNpc& caster,LocalRealmNpc& m,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players,bool auraOnly=false,float healMultiplier=1.f,
                          uint16_t setStacks=0) {
        // 2.65: a caster part carries the id of the spell it belongs to.
        const uint32_t spellId=d.npcCasterPartOf?d.npcCasterPartOf:d.id;
        if(m.dead||!m.health)return;
        // P14 R5 F1 TargetA TARGET_UNIT_CASTER beside TargetB TARGET_UNIT_MASTER (Spell::SelectImplicitTargets handles both): the aura lands on the
        // caster's owner too (Unit::GetCharmerOrOwner: the summoner of a guardian / pet-category summon, npcGuardianPet) - Spirit Bond 39578.
        if(d.npcAlsoMaster&&&m==&caster)
            if(auto* owner=npc(caster.npcSummoner);owner&&owner!=&caster&&owner->npcGuardianPet==caster.guid)npcApplyPositive(caster,*owner,d,players,auraOnly,healMultiplier,setStacks);
        // an aura the creature holds whose negative SPELL_LINK_AURA names this spell made it immune (ApplySpellImmune
        // IMMUNITY_ID): Unit::SpellHitResult returns SPELL_MISS_IMMUNE before anything lands, unless the spell carries
        // SPELL_ATTR0_NO_IMMUNITIES (the stances themselves) - Battle Stance 41099 keeps Berserker Aura 41107 off.
        if(!d.sourceNoImmunities)
            for(const auto& b:m.npcBuffs)if(b.remainingMs||b.indefinite)
                for(const uint32_t immune:localSpellLinkedImmunities(b.spellId))if(immune==spellId){
                    LOG_INFO("[LOCAL_NPC_SPELL] linked immunity npc=",m.guid," spell=",spellId," aura=",b.spellId);return;}
        // P4 a held DISPEL_IMMUNITY (an item's Phantom Strike, aura 41): an aura of that dispel type does not land.
        if(!d.sourceNoImmunities&&d.dispelType&&d.dispelType<16)
            for(const auto& b:m.npcBuffs)if((b.remainingMs||b.indefinite)&&(b.dispelImmuneMask&(1u<<d.dispelType))){
                LOG_INFO("[LOCAL_NPC_SPELL] dispel immunity npc=",m.guid," spell=",spellId," aura=",b.spellId);return;}
        if(spellId==kLocalClearAllDebuffsSpell&&!auraOnly)npcClearDebuffs(m); // 4.1094 spell_gen_clear_debuffs
        // spell_gen_despawn_self: the creature caster's own hit despawns it (DespawnOrUnsummon 1 ms).
        if(!auraOnly&&&m==&caster&&(spellId==25952||spellId==42268)){m.npcDespawnPending=true;m.npcDespawnDelayMs=1;}
        if(const uint32_t faction=localBrewfestRevelerFaction(spellId))m.npcFactionOverride=faction; // 4.1325
        const auto heal=[&](uint32_t amount,bool periodic){
            amount=npcHealingTaken(m,amount);
            const uint32_t effective=std::min(amount,m.maxHealth-m.health);
            m.health+=effective;
            LocalCombatEvent event{0,caster.guid,m.guid,spellId,m.mapId,m.instanceId,amount,effective,0,periodic?LocalCombatEventKind::PeriodicHeal:LocalCombatEventKind::DirectHeal};
            event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=2;event.positiveSpell=true;event.schoolMask=d.schoolMask;
            emitCombatEvent(event,players);
            LOG_INFO("[LOCAL_NPC_HEAL] npc=",caster.guid," spell=",spellId," target=",m.guid," heal=",amount," effective=",effective);
            // SmartAI::HealReceived: the RECEIVE_HEAL rows with the amount healed.
            smartFireEvents(m,kLocalSmartEventReceiveHeal,caster.guid,players,amount);
        };
        // Spell::EffectDispel at an ally: up to `count` of the characters' harmful auras of the dispel type on it -
        // their periodic damage, controls, slows and debuffs - drawn at random (GetDispellableAuraList, urand).
        if(!auraOnly&&d.npcDispelType&&d.npcAllyDispel)npcDispelAllyAuras(caster,m,d);
        if(!auraOnly&&d.npcAllyDispelMechanicMask)npcRemoveMechanics(m,d.npcAllyDispelMechanicMask,d.id,d.npcDispelMechanicCount); // F4 round 4 Spell::EffectDispelMechanic on each ally
        if(!auraOnly) {
            // P14 SpellEffectInfo::CalcValue's PointsPerComboPoint x the caster's points (Unit::GetComboPoints(), SpellInfo.cpp:452-457;
            // spent after the targets are processed) and Unit::SpellPctHealingModsDone's MOD_HEALING_DONE_PERCENT of the caster.
            const float comboHeal=d.npcHealPerCombo*float(std::min<uint8_t>(caster.npcComboPoints,5));
            const float doneMod=npcHealingDoneMultiplier(caster);
            if(d.heal||d.npcHealAmount.set)heal(soloInstanceHeal(m,uint32_t(std::clamp((float(std::max(0,npcEffectAmount(caster,d,d.npcHealAmount)))+comboHeal)*healMultiplier*doneMod,0.f,10000000.f))),false); // 4.1141 a chain jump's multiplier; Solo-Balance instance factor
            // Spell::EffectHealPct / EffectHealMaxHealth (the caster's max health).
            if(d.npcHealPct.set)heal(uint32_t(float(uint64_t(m.maxHealth)*std::clamp(npcEffectAmount(caster,d,d.npcHealPct),0,100)/100)*doneMod),false);
            if(d.npcHealMax)heal(d.npcHealMaxTarget?m.maxHealth-m.health:caster.maxHealth,false); // 4.1807 damage != 0: the target's missing health
            // Spell::EffectEnergize(Pct) on the target's mana.
            // POWER_ENERGY (EffectEnergize misc 3) on a vehicle hull: its kit's energy, up to the kit's maximum. A
            // creature without an energy kit gains nothing (the realm keeps no creature energy pool).
            if(d.npcEnergize.set&&d.npcEnergizePower==3) {
                if(const auto* kit=m.vehicleId?content->vehicleKitFor(m.vehicleId,localVehicleBarEntry(m)):nullptr;kit&&kit->powerType==LocalVehiclePowerType::Energy) {
                    const uint32_t amount=uint32_t(std::max(0,npcEffectAmount(caster,d,d.npcEnergize)));
                    const auto before=m.vehiclePower;
                    m.vehiclePower=uint32_t(std::min<uint64_t>(kit->maxPower,uint64_t(m.vehiclePower)+amount));
                    energizeLog(caster.guid,m,spellId,amount,m.vehiclePower-before,false,players); // P20 LAN272 SMSG_SPELLENERGIZELOG
                    LOG_INFO("[LOCAL_NPC_SPELL] hull energize npc=",caster.guid," spell=",spellId," target=",m.guid," amount=",amount);
                }
            }
            else if((d.npcEnergize.set||d.npcEnergizePct.set)&&m.npcManaReady&&m.npcMaxMana) {
                const uint32_t amount=d.npcEnergize.set?uint32_t(std::max(0,npcEffectAmount(caster,d,d.npcEnergize))):uint32_t(uint64_t(m.npcMaxMana)*std::clamp(npcEffectAmount(caster,d,d.npcEnergizePct),0,100)/100);
                const auto before=m.npcMana;
                m.npcMana=std::min(m.npcMaxMana,m.npcMana+amount);
                energizeLog(caster.guid,m,spellId,amount,m.npcMana-before,true,players); // P20 LAN272 SMSG_SPELLENERGIZELOG
                LOG_INFO("[LOCAL_NPC_SPELL] energize npc=",caster.guid," spell=",spellId," target=",m.guid," amount=",amount);
            }
            // Spell::EffectAddExtraAttacks: the next swing brings them.
            if(d.npcExtraAttacks)m.npcExtraAttacks=uint8_t(std::min<uint32_t>(uint32_t(m.npcExtraAttacks)+d.npcExtraAttacks,10));
        }
        const bool buff=d.npcHaste.set||d.npcDamagePct.set||d.npcDamageFlat.set||d.npcAttackPower.set||d.npcDamageTakenFlat.set||d.npcDamageTakenPct.set||
            d.npcHealingPct.set||d.periodicHeal||d.npcObsModPowerPct||d.npcAttackPowerPct/* P14 */||d.npcTargetArmor/* P14 */||d.npcPeriodicTriggerSpellId||(d.npcCosmetic&&(d.durationMs||d.indefiniteDuration))||
            d.npcSpeed.set||d.npcResistance.set||d.npcCastSpeed.set||d.npcHitChance.set||d.npcCritPct.set||d.npcMeleeTakenPct.set||d.npcDodge.set||d.npcParry.set||d.npcBlock.set||d.npcAbsorb.set||
            d.npcSchoolImmunity||d.npcDamageImmunity||d.npcMechanicImmunity||d.npcMaxHealth.set||d.npcMaxHealthPct.set||d.npcDamageShield.set||
            d.npcProcSpellId||d.npcProcDamage.set||d.npcArmorAmount||d.npcArmorAmountMax||d.npcArmorPerLevel!=0||d.npcArmorPercentWide||
            d.npcSelfControl||d.npcInvisible||d.npcStealthed||d.npcSelfPacify||d.npcLinkedSpellId||d.npcDeflect||d.npcReflect/* 4.1594 */||d.npcSelfDisarmMask||
            d.npcAoeAvoidancePct||d.npcAttackerHitPct[0]||d.npcAttackerHitPct[1]||d.npcAttackerHitPct[2]||d.npcAttackerCritPct|| // 4.1390
            d.npcBaseResistancePct|| // 4.1470
            d.npcSchoolCostPct|| // 4.1515
            d.npcFlightSpeedPct|| // 4.1527
            d.npcHolderPeriodic.set|| // 4.1635
            d.npcHealingDonePct|| // P14
            d.npcSplitDamagePct|| // P14
            d.npcMeleeTakenFlat||d.npcRangedTakenFlat||d.npcSpellCritTakenPct||d.npcCritDamageBonusPct||d.npcMechDurMask|| // P14F2
            d.npcPreventsFleeing|| // 4.1807
            (d.npcPlayerProcSelfCastSpellId&&d.npcPlayerTakenCharges&&&m==&caster); // P14 R5 F8 the Nether Beast's own charge aura
        // Spell::EffectInstaKill on the caster itself.
        if(d.npcInstakillSelf&&&m==&caster&&!m.dead){setNotice(kLocalNoticeInstakillLog,m.guid,m.guid,d.id,m);npcKillSelf(m,players);return;} // P20 LAN272 SMSG_SPELLINSTAKILLLOG
        // Spell::EffectInstaKill at TARGET_UNIT_TARGET_ANY: the creature the cast names (Unit::Kill(caster, target)).
        if(d.npcInstakillTarget&&&m!=&caster&&!m.dead&&m.health){setNotice(kLocalNoticeInstakillLog,m.guid,caster.guid,d.id,caster);killNpcByNpc(m,caster,players);return;} // P20 LAN272 SMSG_SPELLINSTAKILLLOG
        if(!buff)return;
        // AuraEffect::HandlePreventFleeing on a creature: its low-health flight ends (SetControlled(false, FLEEING)),
        // not a fear's.
        if(d.npcPreventsFleeing&&m.fleeMode==2&&std::none_of(m.controls.begin(),m.controls.end(),[](const auto& a){
               return a.remainingMs&&a.kind==uint8_t(LocalNpcControlKind::Fear);})){m.fleeMode=0;m.fleeMs=0;}
        // Aura::CanStackWith: the same spell from another caster stacks only
        // when it carries a periodic effect; otherwise the new application
        // replaces the other caster's (RemoveNoStackAurasDueToAura).
        if(!d.periodicHeal&&!d.npcPeriodicTriggerSpellId&&!d.npcObsModPowerPct&&!d.npcHolderPeriodic.set)npcEraseBuffs(m,[&](const auto& b){return b.spellId==spellId&&b.casterGuid!=caster.guid;});
        // P14 f7 Aura::CanStackWith -> Unit::_RemoveNoStackAurasDueToAura: a held aura of another spell of a SPELL_GROUP_STACK_RULE_EXCLUSIVE
        // group goes when the new one lands, EXCLUSIVE_FROM_SAME_CASTER only the same caster's (Elemental Slave's 3671 -> 3672 -> 3673, group 1121).
        {
            const auto firstOf=[&](uint32_t id){const auto* s=content->spell(id);return s&&s->firstRankSpell?s->firstRankSpell:id;};
            const uint32_t freshFirst=firstOf(spellId);
            npcEraseBuffs(m,[&](const LocalNpcBuff& b){
                if(b.spellId==spellId)return false;
                const auto rule=localSpellGroupStackRule(freshFirst,firstOf(b.spellId));
                return rule==LocalSpellGroupStackRule::Exclusive||(rule==LocalSpellGroupStackRule::ExclusiveFromSameCaster&&b.casterGuid==caster.guid);
            });
        }
        auto existing=std::find_if(m.npcBuffs.begin(),m.npcBuffs.end(),[&](const auto& b){return b.spellId==spellId&&b.casterGuid==caster.guid;});
        const bool created=existing==m.npcBuffs.end();
        if(created){if(m.npcBuffs.size()>=16)return;m.npcBuffs.push_back({});existing=m.npcBuffs.end()-1;}
        if(localFeignDeathKind(spellId))m.npcReactState=255; // 2.79: InitializeReactState when it leaves
        else npcBuffRemoved(m,*existing); // the max-health term is recomputed below
        const uint16_t stacks=setStacks?setStacks:created?uint16_t(1):uint16_t(std::min<uint32_t>(uint32_t(existing->stacks)+1,std::max<uint32_t>({1u,d.maxAuraStacks,d.npcMaxAuraStacks}))); // P14 u16; setStacks: Aura::SetStackAmount
        const uint32_t next=d.periodicHeal?(created||!existing->periodicNextMs?d.periodicIntervalMs:existing->periodicNextMs):(d.npcPeriodicTriggerSpellId?(created||!existing->periodicNextMs?d.npcPeriodicTriggerIntervalMs:existing->periodicNextMs):(d.npcObsModPowerPct?(created||!existing->periodicNextMs?d.npcObsModPowerIntervalMs:existing->periodicNextMs):0));
        LocalNpcBuff b;b.spellId=spellId;b.casterGuid=caster.guid;b.stacks=stacks;b.durationMs=d.durationMs;b.remainingMs=d.durationMs;b.indefinite=!d.durationMs&&d.indefiniteDuration;
        // P14 Unit::CalcSpellDuration of a finishing move: base + (max - base) x the caster's points / 5 (Life Burst 57143's aura on
        // the hull: 5 s a point), the points still held while the targets are processed.
        if(d.npcNeedsComboPoints&&d.npcDurationMaxMs>d.durationMs&&caster.npcComboPoints&&!b.indefinite) {
            b.durationMs+=uint32_t(uint64_t(d.npcDurationMaxMs-d.durationMs)*std::min<uint8_t>(caster.npcComboPoints,5)/5);b.remainingMs=b.durationMs;}
        b.healingDonePct=int16_t(std::clamp<int32_t>(int32_t(d.npcHealingDonePct)*stacks,-100,1000)); // P14
        const auto scaled=[&](const LocalSpellDefinition::NpcAmount& a){return a.set?int32_t(std::clamp<int64_t>(int64_t(npcEffectAmount(caster,d,a))*stacks,-100000,100000)):0;};
        b.hastePct=std::clamp(scaled(d.npcHaste),-10000,1000);/* 3.11: a negative amount multiplies the attack time, any magnitude; 3.15: down to -10000 (Sartura's Whirlwind) */b.damagePct=std::clamp(scaled(d.npcDamagePct),-99,10000)/* 4.1554 */;b.damageFlat=scaled(d.npcDamageFlat);b.attackPower=scaled(d.npcAttackPower);b.attackPowerPct=d.npcAttackPowerPct?std::clamp<int32_t>(int32_t(d.npcAttackPowerPct)*stacks,-100,1000):0; // P14
        b.targetArmor=d.npcTargetArmor?std::clamp<int32_t>(d.npcTargetArmor*int32_t(stacks),-100000,0):0; // P14 MOD_TARGET_RESISTANCE x the stack (GetTotalAuraModifierByMiscMask)
        b.meleeTakenFlat=scaled({d.npcMeleeTakenFlat,d.npcMeleeTakenFlat,0.f,false,true});b.rangedTakenFlat=scaled({d.npcRangedTakenFlat,d.npcRangedTakenFlat,0.f,false,true}); // P14F2
        if(d.npcMechDurMask){b.mechDurMask=d.npcMechDurMask;b.mechDurPct=d.npcMechDurPct;} // P14F2 one aura's mechanics and amount
        if(d.npcCritDamageBonusPct)b.critDamageBonusPct=int16_t(std::min<int32_t>(1000,int32_t(d.npcCritDamageBonusPct)*int32_t(stacks))); // P14F2
        if(d.npcSpellCritTakenPct){b.spellCritTakenPct=std::min<int32_t>(100,int32_t(d.npcSpellCritTakenPct)*int32_t(stacks));b.spellCritTakenSchool=d.npcSpellCritTakenMask;} // P14F2
        b.damageTakenFlat=scaled(d.npcDamageTakenFlat);b.damageTakenPct=std::clamp(scaled(d.npcDamageTakenPct),-100,10000); /* 4.1473 Hopeless 29125 */b.healingPct=std::clamp(scaled(d.npcHealingPct),-100,1000); // 4.1127 a creature's own raise too
        b.damagePctSchool=d.npcDamagePctSchool;b.damageFlatSchool=d.npcDamageFlatSchool;b.damageTakenSchool=d.npcDamageTakenSchool;
        b.damageTakenPct2=std::clamp(scaled(d.npcDamageTakenPct2),-100,10000); // P14 up to +10000 % as the first (Elemental Shield's +1100 %)b.damageTakenSchool2=d.npcDamageTakenSchool2; // 4.1131
        b.damagePct2=std::clamp(scaled(d.npcDamagePct2),-99,10000);b.damagePctSchool2=d.npcDamagePctSchool2; // 4.1454
        b.damageFlat2=scaled(d.npcDamageFlat2);b.damageFlatSchool2=d.npcDamageFlatSchool2; // P14 R5 F1
        b.schoolCostPct=d.npcSchoolCostPct;b.schoolCostMask=d.npcSchoolCostMask; // 4.1515
        b.flightSpeedPct=d.npcFlightSpeedPct;b.flightSpeedStacks=d.npcFlightSpeedStacks; // 4.1527
        b.procDamageOnly=d.npcProcDamageOnly; // 4.1133
        b.procCriticalOnly=d.npcProcCriticalOnly; // 4.1325
        b.procHitMask=d.npcProcHitMask; // P14
        b.procPpmMilli=d.npcProcPpmMilli; // 4.1461
        if(d.periodicHeal){b.periodicHeal=soloInstanceHeal(m,uint32_t(std::min<int64_t>(1000000,int64_t(float(std::max(0,npcEffectAmount(caster,d,d.npcPeriodicHealAmount)))*npcHealingDoneMultiplier(caster))*stacks)));/* Solo-Balance instance factor */b.periodicIntervalMs=d.periodicIntervalMs;b.periodicNextMs=next;} // P14 the caster's healing done at the application
        b.periodicTriggerSpellId2=d.npcPeriodicTriggerSpellId2; // 4.1454
        // the holder's own periodic damage (HandlePeriodicDamageAurasTick on the aura owner), x stacks; its first tick
        // one amplitude after the application, a refresh keeping the running timer.
        if(d.npcHolderPeriodic.set) {
            b.holderDamage=uint32_t(std::min<int64_t>(1000000,int64_t(std::max(0,npcEffectAmount(caster,d,d.npcHolderPeriodic)))*stacks));
            b.holderIntervalMs=d.npcHolderPeriodicIntervalMs;b.holderSchool=d.schoolMask;b.holderPct=d.npcHolderPeriodicPct;b.holderLeech=d.npcHolderLeech; // P14
            b.holderNextMs=created||!existing->holderNextMs?d.npcHolderPeriodicIntervalMs:existing->holderNextMs;
        }
        if(d.npcPeriodicTriggerSpellId){b.periodicTriggerSpellId=d.npcPeriodicTriggerSpellId;b.periodicIntervalMs=d.npcPeriodicTriggerIntervalMs;b.periodicNextMs=d.npcPeriodicTriggerAtOnce?1:next;} // 4.1126
        // P14 the stack blast's tick: a new stack keeps the running timer (refreshPeriodic false at a StackAmount of 2 or more).
        if(d.npcStackBlastSpellId)b.stackBlastNextMs=created||!existing->stackBlastNextMs?d.npcStackBlastIntervalMs:existing->stackBlastNextMs;
        if(d.npcPerSecondCost&&caster.guid==m.guid){b.perSecondCost=d.npcPerSecondCost;b.perSecondHealth=d.npcPerSecondHealth;} // 4.1812 its own aura's per-second drain
        // AuraEffect::CalculateAmount rolls a WITH_VALUE aura's die at each application: every tick casts with it.
        if(d.npcPeriodicTriggerHasValue&&d.npcPeriodicTriggerValueHigh>d.npcPeriodicTriggerValue)
            b.periodicTriggerValue=d.npcPeriodicTriggerValue+int32_t(meleeRoll(uint32_t(d.npcPeriodicTriggerValueHigh-d.npcPeriodicTriggerValue)));
        if(d.npcObsModPowerPct){b.obsModPowerPct=d.npcObsModPowerPct;b.periodicIntervalMs=d.npcObsModPowerIntervalMs;b.periodicNextMs=next;} // 3.17
        if(d.npcObsModHealthPct){b.obsModHealthPct=d.npcObsModHealthPct;b.periodicIntervalMs=d.npcObsModHealthIntervalMs;b.periodicNextMs=next;} // 4.1443
        // amounts. Speed and resistance, cast speed, hit chance and the
        // avoidance percentages; SCHOOL_ABSORB's pool; the immunities; the
        // damage shield (its own school); the proc definition.
        b.speedPct=std::clamp(scaled(d.npcSpeed),-99,1000);b.resistance=scaled(d.npcResistance);b.resistanceSchool=d.npcResistanceSchool;b.resistance2=scaled(d.npcResistance2);b.resistanceSchool2=d.npcResistanceSchool2; // P14 F1 round 3
        // MOD_BASE_RESISTANCE_PCT: the share of the holder's template resistance in the school, as a resistance amount
        // (Unit::HandleStatFlatModifier BASE_PCT on the base value) - a buff of its own school alone.
        if(d.npcBaseResistancePct&&(!b.resistanceSchool||b.resistanceSchool==d.npcBaseResistanceSchool))if(const auto* def=content->npc(m.entry)) {
            b.resistance+=int32_t(int64_t(localResistanceForMask(def->resistances,d.npcBaseResistanceSchool))*d.npcBaseResistancePct/100);b.resistanceSchool=d.npcBaseResistanceSchool;}
        b.castSpeedPct=std::clamp(scaled(d.npcCastSpeed),-99,1000);b.hitChancePct=std::clamp(scaled(d.npcHitChance),-100,100);
        b.critPct=std::clamp(scaled(d.npcCritPct),-100,100);b.meleeTakenPct=std::clamp(scaled(d.npcMeleeTakenPct),-99,1000);b.doneMeleeFlags=d.npcDoneMeleeFlags;b.doneMeleeChance=d.npcDoneMeleeChance;b.doneMeleeCharges=d.npcDoneMeleeCharges;b.takenHitFlags=d.npcTakenHitFlags;b.takenHitMask=d.npcTakenHitMask;b.takenHitChance=d.npcTakenHitChance;b.takenHitCharges=d.npcTakenHitCharges;if(d.npcPlayerProcSelfCastSpellId&&d.npcPlayerTakenCharges&&!d.npcTakenHitCharges&&&m==&caster){b.takenHitFlags=d.npcPlayerTakenChargeFlags;b.takenHitChance=100;b.takenHitCharges=d.npcPlayerTakenCharges;b.takenHitCastSpell=d.npcPlayerProcSelfCastSpellId;}/* P14 R5 F8 */b.dodgePct=std::clamp(scaled(d.npcDodge),-100,100);b.deflectPct=d.npcDeflect;b.enemyDodgePct=d.npcEnemyDodge;b.dispelResistPct=d.npcDispelResist;/* 4.1897 */b.reflectPct=d.npcReflect;b.reflectSchool=d.npcReflectSchool;/* 4.1594 */b.reflectCharges=d.npcReflectCharges;/* P14 */b.disarmMask|=d.npcSelfDisarmMask;/* 4.1499 */b.aoeAvoidancePct=d.npcAoeAvoidancePct;b.aoeAvoidanceSchool=d.npcAoeAvoidanceSchool;b.attackerMeleeHitPct=d.npcAttackerHitPct[0];b.attackerRangedHitPct=d.npcAttackerHitPct[1];b.attackerSpellHitPct=d.npcAttackerHitPct[2];b.attackerSpellHitMask=d.npcAttackerSpellHitMask;b.attackerCritPct=d.npcAttackerCritPct;/* 4.1390 */b.parryPct=std::clamp(scaled(d.npcParry),-100,100);b.blockPct=std::clamp(scaled(d.npcBlock),-100,100);
        b.absorbRemaining=soloInstanceHeal(m,uint32_t(std::max(0,scaled(d.npcAbsorb))));/* Solo-Balance instance factor */b.absorbSchool=d.npcAbsorbSchool;b.manaShieldMultiplier=d.npcManaShieldMultiplier; // 4.1363
        b.absorbSpentCast=d.npcAbsorbSpentCastSpellId;b.absorbSpentThreshold=d.npcAbsorbSpentThreshold; // 4.1461
        b.absorbCounts=d.npcAbsorbCharges;b.absorbCharges=0; // P14 F5
        b.splitPct=d.npcSplitDamagePct;b.splitSchool=d.npcSplitDamageSchool; // P14 SPLIT_DAMAGE_PCT (casterGuid takes the share)
        b.schoolImmunity=d.npcSchoolImmunity;b.damageImmunity=d.npcDamageImmunity;b.mechanicImmunity=d.npcMechanicImmunity;
        b.damageShield=uint32_t(std::max(0,scaled(d.npcDamageShield)));b.damageShieldSchool=uint8_t(d.schoolMask&127u);
        b.procSpellId=d.npcProcSpellId;b.procFlags=d.npcProcFlags;b.procChance=d.npcProcChance;b.procCharges=d.npcProcCharges;b.procFrontOnly=d.npcProcFrontOnly;b.procCooldownMs=d.npcProcCooldownMs;
        b.procDamage=uint32_t(std::max(0,scaled(d.npcProcDamage)));b.procSchool=uint8_t(d.schoolMask&127u);
        // 2.39: a self stun / root (Unit::SetControlled on the aura owner), invisibility.
        b.selfControl=&m==&caster?d.npcSelfControl:uint8_t(0);b.invisible=d.npcInvisible;b.invisibleType=d.npcInvisibleType;b.invisibility=d.npcInvisibleAmount;b.stealth=d.npcStealth;b.stealthed=d.npcStealthed;
        // The armor term on the creature itself (MOD_RESISTANCE on school 1, any
        // sign) joins its damageTaken as an armor-like flat reduction is not
        // modelled for creatures; it travels as resistance of school 1.
        if(d.npcArmorAmount||d.npcArmorAmountMax||d.npcArmorPerLevel!=0){b.resistance+=int32_t(std::clamp<int64_t>(int64_t(npcArmorAmount(d,caster.level))*stacks,-100000,100000));b.resistanceSchool|=1;}
        // MOD_INCREASE_HEALTH / _PERCENT: applied to max health now, the
        // delta remembered for the removal (Unit will keep its health
        // percentage under the percent form; the flat form adds its amount).
        if(d.npcMaxHealthPct.set) {
            const int32_t pct=std::clamp(scaled(d.npcMaxHealthPct),-99,1000);
            const float ratio=m.maxHealth?float(m.health)/float(m.maxHealth):1.f;
            const uint32_t before=m.maxHealth;
            m.maxHealth=uint32_t(std::clamp<int64_t>(int64_t(before)*(100+pct)/100,1,1000000000));
            m.health=std::clamp<uint32_t>(uint32_t(float(m.maxHealth)*ratio),1u,m.maxHealth);
            b.maxHealth=int32_t(int64_t(m.maxHealth)-int64_t(before));b.maxHealthPct=pct;
        } else if(d.npcMaxHealth.set) {
            const int32_t delta=std::clamp(scaled(d.npcMaxHealth),-1000000,1000000);
            const uint32_t before=m.maxHealth;
            m.maxHealth=uint32_t(std::clamp<int64_t>(int64_t(before)+delta,1,1000000000));
            const int64_t applied=int64_t(m.maxHealth)-int64_t(before);
            // P14 SPELL_AURA_MOD_INCREASE_HEALTH_2 (230, AuraEffect::HandleAuraModIncreaseMaxHealth): the old health percentage of the
            // new maximum, ceil, at least 1 - not the amount added to the health (HandleAuraModIncreaseHealth's form).
            if(d.npcMaxHealthKeepPct){if(m.health)m.health=std::clamp<uint32_t>(uint32_t(std::ceil(double(m.maxHealth)*(before?double(m.health)/double(before):1.0))),1u,m.maxHealth);}
            else m.health=uint32_t(std::clamp<int64_t>(int64_t(m.health)+applied,1,int64_t(m.maxHealth)));
            b.maxHealth=int32_t(applied);b.maxHealthPct=0;b.maxHealthKeepPct=d.npcMaxHealthKeepPct;
        }
        // P14 an APPLY_AREA_AURA_ENEMY aura (npcEnemyAreaAuraRadius): UnitAura::FillTargetMap never lists the owner - it holds the aura
        // bare (its time, stacks and caster), the effects land on the characters around it (tickNpcEnemyAreaAuras).
        if(d.npcEnemyAreaAuraRadius>0.f){LocalNpcBuff bare;bare.spellId=b.spellId;bare.casterGuid=b.casterGuid;bare.stacks=b.stacks;
            bare.durationMs=b.durationMs;bare.remainingMs=b.remainingMs;bare.indefinite=b.indefinite;b=bare;}
        *existing=b;
        npcRescaleSwingTimers(m); // 3.15: a haste buff applied rescales the running swing
        LOG_INFO("[LOCAL_NPC_BUFF] apply npc=",caster.guid," spell=",spellId," target=",m.guid," haste=",b.hastePct," dmgPct=",b.damagePct," dmgFlat=",b.damageFlat," ap=",b.attackPower," stacks=",unsigned(stacks)," durationMs=",b.durationMs,
                 " speed=",b.speedPct," absorb=",b.absorbRemaining," shield=",b.damageShield," proc=",b.procSpellId," maxHealth=",b.maxHealth);
        // AuraEffect::HandleAuraLinked (apply / reapply): the holder casts
        // the linked spell on itself, triggered.
        if(d.npcLinkedSpellId)if(const auto* linked=content->spell(d.npcLinkedSpellId);linked&&npcSpellUsable(linked,1))npcApplyPositive(m,m,*linked,players);
    }
    /// SpellEffectInfo::CalcValue for a signed aura amount.
    int32_t npcEffectAmount(const LocalRealmNpc& n,const LocalSpellDefinition& d,const LocalSpellDefinition::NpcAmount& a) {
        if(!a.set)return 0;
        const int64_t rolled=a.low+(a.high>a.low?int64_t(meleeRoll(uint32_t(a.high-a.low))):0);
        int32_t level=int32_t(n.level);
        if(d.maxLevel&&level>int32_t(d.maxLevel))level=int32_t(d.maxLevel);
        else if(level<int32_t(d.baseLevel))level=int32_t(d.baseLevel);
        level-=int32_t(std::max<uint32_t>(d.baseLevel,d.spellLevel));
        float value=float(rolled+(a.perLevel!=0?int64_t(int32_t(float(level)*a.perLevel)):0));
        if(a.perLevel==0&&a.scales)value*=npcDamageScale(n,d.npcScales,d.spellLevel);
        return int32_t(std::clamp(value,-1000000.f,1000000.f));
    }
    /// P14 Unit::SpellPctHealingModsDone: GetTotalAuraMultiplier(SPELL_AURA_MOD_HEALING_DONE_PERCENT) of the creature caster.
    static float npcHealingDoneMultiplier(const LocalRealmNpc& caster) {
        float f=1.f;
        for(const auto& b:caster.npcBuffs)if((b.remainingMs||b.indefinite)&&b.healingDonePct)f*=float(100+b.healingDonePct)/100.f;
        return f;
    }
    /// Unit::SpellHealingBonusTaken's MOD_HEALING_PCT for a creature target.
    /// 3.58 GetMaxNegativeAuraModifier then GetMaxPositiveAuraModifier, each
    /// AddPct on the taken multiplier (Unit::SpellHealingBonusTaken).
    uint32_t npcHealingTaken(const LocalRealmNpc& m,uint32_t amount) const {
        int32_t least=0,most=0;
        for(const auto& b:m.npcBuffs){least=std::min(least,b.healingPct);most=std::max(most,b.healingPct);}
        const float multiplier=(1.f+float(std::max(-100,least))/100.f)*(1.f+float(most)/100.f);
        return uint32_t(std::clamp(double(float(amount)*multiplier),0.0,4294967295.0));
    }
    /// The creature's own melee modifiers from its buffs: attack time, damage.
    float npcMeleeHasteMultiplier(const LocalRealmNpc& n) const {
        float m=1.f;
        for(size_t i=0;i<n.npcBuffs.size();++i) {
            const auto& b=n.npcBuffs[i];
            // AuraEffect::HandleModMeleeSpeedPct: in an EXCLUSIVE_SAME_EFFECT
            // group only the strongest amount applies (the first of equals).
            if(b.sameEffectGroup&&b.hastePct&&std::any_of(n.npcBuffs.begin(),n.npcBuffs.end(),[&](const LocalNpcBuff& o){
                const auto j=size_t(&o-n.npcBuffs.data());
                return j!=i&&o.sameEffectGroup==b.sameEffectGroup&&o.hastePct&&
                    (std::abs(o.hastePct)>std::abs(b.hastePct)||(std::abs(o.hastePct)==std::abs(b.hastePct)&&j<i));}))continue;
            if(b.hastePct>0)m*=100.f/float(100+std::min(b.hastePct,1000));else if(b.hastePct<0)m*=float(100-std::max(b.hastePct,-10000))/100.f;
        }
        return m;
    }
    /// 3.15 Unit::ApplyAttackTimePercentMod keeps the remaining share of a
    /// swing when a haste aura comes or goes (remainingTimePct): the running
    /// timers scale with the multiplier's change - Sartura's Whirlwind (-9900)
    /// holds the swing for its 15 s, then it resumes where it stood.
    void npcRescaleSwingTimers(LocalRealmNpc& n) {
        const float m=npcMeleeHasteMultiplier(n);
        if(m==n.npcHasteApplied)return;
        if(n.npcHasteApplied>0.f){const float f=m/n.npcHasteApplied;n.attackTimer*=f;n.npcOffhandTimer*=f;}
        LOG_INFO("[LOCAL_NPC_HASTE] rescale npc=",n.guid," from=",n.npcHasteApplied," to=",m," timer=",n.attackTimer);
        n.npcHasteApplied=m;
    }
    /// Unit::UpdateDamagePhysical / MeleeDamageBonusDone for the creature's
    /// physical damage: (weapon + flat + AP change/14 x 2.0 x DamageModifier) x (1 + pct).
    /// 3.54 the catalog's damage already holds the base attack power; a buff
    /// or a character's reduction (Demoralizing Shout) changes the total,
    /// which Unit::GetTotalAttackPowerValue floors at zero, and
    /// Creature::CalculateMinMaxDamage multiplies the change's share by the
    /// template's DamageModifier as it does the base's.
    // a swing's weapon damage: urand between Creature::CalculateMinMaxDamage's minimum and maximum at the
    // creature's level, else the catalog's single value.
    uint32_t npcWeaponRoll(const LocalRealmNpc& n,const LocalNpcDefinition& def) {
        float low=0,high=0;
        if(!localCreatureMeleeRange(n.difficultyEntry?n.difficultyEntry:n.entry,n.level,low,high))return def.damage; // 4.1047 the heroic template
        const auto lo=uint32_t(std::min(low,1000000.f)),hi=uint32_t(std::min(high,1000000.f));
        return hi>lo?lo+meleeRoll(hi-lo):lo;
    }
    float npcAttackSeconds(const LocalRealmNpc& n) const {return localCreatureAttackSeconds(n.difficultyEntry?n.difficultyEntry:n.entry);} // 4.988 BaseAttackTime (4.1047 heroic)
    // P14 Unit::CalcArmorReducedDamage: armor += the attacker's GetTotalAuraModifierByMiscMask(SPELL_AURA_MOD_TARGET_RESISTANCE,
    // SPELL_SCHOOL_MASK_NORMAL), floored at 0 - the victim's armor against the creature's melee and physical spell hits (Brute Force 54678).
    uint32_t npcVictimArmor(const LocalRealmNpc& n,uint32_t armor) const {
        int64_t mod=0;for(const auto& b:n.npcBuffs)if(b.targetArmor&&(b.remainingMs||b.indefinite))mod+=b.targetArmor;
        return uint32_t(std::max<int64_t>(0,int64_t(armor)+mod));
    }
    uint32_t npcMeleeDamage(const LocalRealmNpc& n,uint32_t weapon,uint8_t schoolMask=1) const {
        int64_t flat=0;float pct=1.f;int64_t ap=0;float apMultiplier=1.f;
        for(const auto& b:n.npcBuffs){if(b.damageFlatSchool&schoolMask)flat+=b.damageFlat;if(b.damagePctSchool&schoolMask)pct*=1.f+float(b.damagePct)/100.f;ap+=b.attackPower;
            if(b.attackPowerPct&&(b.remainingMs||b.indefinite))apMultiplier*=1.f+float(b.attackPowerPct)/100.f; // P14 TOTAL_PCT of UNIT_MOD_ATTACK_POWER (GetTotalAuraMultiplier)
            if(b.damagePct2&&(b.damagePctSchool2&schoolMask))pct*=1.f+float(b.damagePct2)/100.f; // 4.1454 a buff's second effect of other schools
            if(b.damageFlat2&&(b.damageFlatSchool2&schoolMask))flat+=b.damageFlat2;} // P14 R5 F1 the flat second effect
        const auto* def=content?content->npc(n.entry):nullptr;
        const int64_t baseAp=def?int64_t(def->attackPower):0;
        const float modifier=def?def->damageModifier:1.f;
        // P14 Unit::GetTotalAttackPowerValue: (ATTACK_POWER + MODS) x (1 + MULTIPLIER) - a MOD_ATTACK_POWER_PCT scales base and flat alike.
        const int64_t change=int64_t(float(std::max<int64_t>(0,baseAp+ap))*std::max(0.f,apMultiplier))-baseAp;
        const int64_t base=int64_t(weapon)+flat+int64_t(float(change)/14.f*2.f*modifier);
        return soloDamage(n,uint32_t(std::clamp<int64_t>(int64_t(float(std::max<int64_t>(0,base))*pct),0,1000000))); // Solo-Balance x1.5 (own value)
    }
    /// Unit::SpellDamageBonusTaken / MeleeDamageBonusTaken on a creature:
    /// flat and percentage damage-taken modifiers of its buffs.
    /// 2.64: a melee attack (a white swing or a melee-class spell) also takes
    /// MOD_MELEE_DAMAGE_TAKEN_PCT (MeleeDamageBonusTaken, attType != RANGED).
    uint32_t npcDamageTaken(const LocalRealmNpc& n,uint32_t damage,uint8_t schoolMask,bool melee=false,uint32_t mechanicMask=0,bool area=false,bool ranged=false) const {
        int64_t flat=0;float pct=1.f;
        // Unit::CalculateAOEDamageReduction: an area hit times every MOD_AOE_DAMAGE_AVOIDANCE of its schools.
        if(area)for(const auto& b:n.npcBuffs)if((b.remainingMs||b.indefinite)&&b.aoeAvoidancePct&&(b.aoeAvoidanceSchool&schoolMask))pct*=1.f+float(b.aoeAvoidancePct)/100.f;
        for(const auto& b:n.npcBuffs)if(b.damageTakenSchool&schoolMask)flat+=b.damageTakenFlat;
        // P14F2 Unit::MeleeDamageBonusTaken: MOD_MELEE_DAMAGE_TAKEN (attType != RANGED) / MOD_RANGED_DAMAGE_TAKEN (RANGED), any school.
        if(melee||ranged)for(const auto& b:n.npcBuffs)if(b.remainingMs||b.indefinite)flat+=melee?b.meleeTakenFlat:b.rangedTakenFlat;
        // GetTotalAuraMultiplierByMiscMask(MOD_DAMAGE_PERCENT_TAKEN): a
        // same-effect group's strongest only (Curse of the Elements, 1101).
        pct*=npcBuffMultiplier(n,&LocalNpcBuff::damageTakenPct,&LocalNpcBuff::damageTakenGroup,uint8_t(schoolMask),&LocalNpcBuff::damageTakenSchool);
        // a buff's second effect of other schools: its own multiplier (GetTotalAuraMultiplierByMiscMask per effect).
        for(const auto& b:n.npcBuffs)if((b.remainingMs||b.indefinite)&&b.damageTakenPct2&&(b.damageTakenSchool2&schoolMask))pct*=1.f+float(b.damageTakenPct2)/100.f;
        if(melee)for(const auto& b:n.npcBuffs)if(b.meleeTakenPct)pct*=1.f+float(b.meleeTakenPct)/100.f;
        // Unit::SpellDamageBonusTaken's MOD_MECHANIC_DAMAGE_TAKEN_PERCENT:
        // the largest increase and the largest decrease of the hit's mechanics
        // (Unit::MeleeDamageBonusTaken multiplies them; bleed group 1033 keeps
        // one such aura, so both read the same).
        if(mechanicMask) {
            int32_t most=0,least=0;
            for(const auto& b:n.npcBuffs)if(b.mechanicTakenPct&&b.mechanicTaken<32&&(mechanicMask&(1u<<b.mechanicTaken))){
                if(b.mechanicTakenPct>0)most=std::max(most,b.mechanicTakenPct);else least=std::min(least,b.mechanicTakenPct);}
            pct*=(1.f+float(most)/100.f)*(1.f+float(least)/100.f);
        }
        if(!flat&&pct==1.f)return damage;
        return uint32_t(std::clamp<int64_t>(int64_t(float(std::max<int64_t>(0,int64_t(damage)+flat))*pct),0,1000000));
    }
    /// The creature buffs' lifetime and periodic ticks.
    bool tickNpcBuffs(LocalRealmNpc& n,uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
        if(n.npcBuffs.empty())return false;
        bool changed=false;
        // spell_rog_savage_combat: the debuff ends once its rogue holds no poison on the creature.
        for(auto& b:n.npcBuffs)if((b.spellId==58683||b.spellId==58684)&&(b.remainingMs||b.indefinite)&&!npcHasCasterPoison(n,b.casterGuid))
            {b.remainingMs=0;b.indefinite=false;changed=true;}
        // a channel's entry aura goes once its caster no longer channels the spell (Spell::finish / cancel).
        for(auto& b:n.npcBuffs)if(b.channelBound&&b.indefinite) {
            const auto* c=npc(b.casterGuid);
            if(!c||c->dead||c->npcDespawned||c->npcUnsummoned||!c->npcChanneling||c->npcCastingSpellId!=b.spellId){b.indefinite=false;b.remainingMs=0;changed=true;}
        }
        // AuraEffect::HandlePeriodicDamageAurasTick on the holder of a creature-side aura (npcHolderPeriodic: Unholy
        // Frenzy's fire on the ally): the ticks due in this step (within the time the aura had left), then the damage -
        // after the pass, so a lethal tick does not end the buff list under the loop. The tick takes the holder's
        // damage-taken auras and armor for a physical school; a killing tick is the aura caster's kill (its own if gone).
        // Deviation: no resistances, absorbs or periodic proc events of the holder.
        {
            struct HolderTick{uint64_t caster;uint32_t spell,amount;uint8_t school;bool pct;float leech;};
            std::vector<HolderTick> due;
            for(auto& b:n.npcBuffs) {
                if(!b.holderIntervalMs||!b.holderDamage||n.dead||!(b.remainingMs||b.indefinite))continue;
                uint32_t budget=b.indefinite?elapsedMs:std::min(elapsedMs,b.remainingMs);
                while(budget) {
                    const auto step=std::min(budget,b.holderNextMs);b.holderNextMs-=step;budget-=step;
                    if(b.holderNextMs)break;
                    b.holderNextMs=b.holderIntervalMs;due.push_back({b.casterGuid,b.spellId,b.holderDamage,b.holderSchool,b.holderPct,b.holderLeech});
                }
            }
            for(const auto& t:due) {
                if(n.dead||!n.health)break;
                uint32_t amount=0;
                // P14 PERIODIC_DAMAGE_PERCENT: ceil(amount % of the holder's maximum health), without the taken bonuses or armor
                // (the character side's 2.90 reading).
                if(t.pct)amount=uint32_t((uint64_t(n.maxHealth)*std::min<uint32_t>(t.amount,100u)+99u)/100u);
                else {
                    amount=npcDamageTaken(n,t.amount,t.school?t.school:uint8_t(1));
                    // P14 Unit::CalcArmorReducedDamage(caster, ...) from HandlePeriodicDamageAurasTick (SpellAuraEffects.cpp:6353): the aura
                    // caster's SPELL_AURA_MOD_TARGET_RESISTANCE of the physical school is added to the holder's armor (npcVictimArmor).
                    if(t.school==1){const auto* def=content->npc(n.entry);const uint32_t armor=def?def->armor:0;const auto* c=npc(t.caster);
                        amount=localArmorReducedDamage(amount,c?npcVictimArmor(*c,armor):armor,n.level);}
                }
                if(!amount)continue;
                const bool lethal=amount>=n.health;const auto effective=std::min(amount,n.health);
                if(!lethal)n.health-=amount;
                // P14 R6 F1 HandlePeriodicHealthLeechAuraTick: the aura's caster heals the damage dealt times the multiplier (Void Servant leech 34239).
                if(t.leech>0){if(auto* c=npc(t.caster);c&&!c->dead&&c->health)c->health=std::min<uint32_t>(c->maxHealth,c->health+uint32_t(std::min<double>(1e9,double(effective)*t.leech)));}
                LocalCombatEvent event{0,t.caster,n.guid,t.spell,n.mapId,n.instanceId,amount,effective,0,LocalCombatEventKind::PeriodicDamage,lethal};
                event.schoolMask=t.school;event.attackType=LocalCombatAttackType::Magic;emitCombatEvent(event,players);
                changed=true;
                if(!lethal){smartFireEvents(n,kLocalSmartEventDamaged,t.caster,players,amount);continue;}
                auto* killer=npc(t.caster);
                killNpcByNpc(n,killer&&!killer->dead?*killer:n,players);
                return true;
            }
        }
        // P14 spell_voa_overcharge_aura (kLocalNpcStackBlast): each tick of the buff's PERIODIC_DUMMY, at the threshold's stacks the
        // holder casts the blast at itself (triggered) and dies (Unit::Kill(target, target)) - after the pass, as the holder ticks.
        {
            uint32_t blastSpell=0;
            for(auto& b:n.npcBuffs) {
                const auto* bd=b.stackBlastNextMs&&(b.remainingMs||b.indefinite)?content->spell(b.spellId):nullptr;
                if(!bd||!bd->npcStackBlastSpellId||n.dead)continue;
                uint32_t budget=b.indefinite?elapsedMs:std::min(elapsedMs,b.remainingMs);
                while(budget&&!blastSpell) {
                    const auto step=std::min(budget,b.stackBlastNextMs);b.stackBlastNextMs-=step;budget-=step;
                    if(b.stackBlastNextMs)break;
                    b.stackBlastNextMs=bd->npcStackBlastIntervalMs;
                    if(b.stacks>=bd->npcStackBlastStacks)blastSpell=bd->npcStackBlastSpellId;
                }
                if(blastSpell)break;
            }
            if(blastSpell&&!n.dead&&n.health) {
                const uint64_t guid=n.guid;
                if(const auto* blast=content->spell(blastSpell);npcSpellUsable(blast,1)) {
                    LOG_INFO("[LOCAL_NPC_MECHANISM] stack blast npc=",guid," spell=",blastSpell);
                    emitCombatEvent(localNpcSpellPhase(n,*blast,LocalCombatEventKind::SpellCast,guid),players);
                    npcSpellEffects(n,*blast,guid,players,false,false,0,1);
                    if(auto* again=npc(guid))emitCombatEvent(localNpcSpellPhase(*again,*blast,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
                }
                if(auto* self=npc(guid);self&&!self->dead&&self->health)killNpcByNpc(*self,*self,players);
                return true;
            }
        }
        for(auto& b:n.npcBuffs) {
            // Aura::UpdateOwner: the duration runs down first, then the
            // effects tick, so a tick due at the very end still lands.
            const uint32_t before=b.remainingMs;
            if(!b.indefinite){b.remainingMs-=std::min(b.remainingMs,elapsedMs);changed=true;}
            if(b.periodicIntervalMs&&(before||b.indefinite)&&!n.dead) {
                uint32_t budget=b.indefinite?elapsedMs:std::min(elapsedMs,before);
                while(budget) {
                    const auto step=std::min(budget,b.periodicNextMs);b.periodicNextMs-=step;budget-=step;
                    if(b.periodicNextMs)break;
                    b.periodicNextMs=b.periodicIntervalMs;
                    // Aura::Update's ManaPerSecond before the second's tick: the hull's vehicle energy pays it, else the
                    // aura goes (a creature's own energy pool is empty: it goes at the first second).
                    if(b.perSecondCost) {
                        if(b.perSecondHealth&&int64_t(n.health)>int64_t(b.perSecondCost))n.health-=b.perSecondCost; // P14 f7 Aura::Update POWER_HEALTH: ModifyHealth(-cost) while above it
                        else if(!b.perSecondHealth&&n.vehicleId&&n.vehiclePower>=b.perSecondCost)n.vehiclePower-=b.perSecondCost;
                        else{LOG_INFO("[LOCAL_VEHICLE] per-second drain ends npc=",n.guid," spell=",b.spellId," power=",n.vehiclePower);b.remainingMs=0;b.indefinite=false;b.periodicIntervalMs=0;changed=true;break;}
                    }
                    if(b.periodicHeal&&n.health<n.maxHealth) {
                        const uint32_t amount=npcHealingTaken(n,b.periodicHeal);const uint32_t effective=std::min(amount,n.maxHealth-n.health);
                        n.health+=effective;
                        LocalCombatEvent event{0,b.casterGuid,n.guid,b.spellId,n.mapId,n.instanceId,amount,effective,0,LocalCombatEventKind::PeriodicHeal};
                        event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=2;event.positiveSpell=true;
                        emitCombatEvent(event,players);
                        smartFireEvents(n,kLocalSmartEventReceiveHeal,b.casterGuid,players,amount);
                    }
                    // AuraEffect::HandleObsModHealthAuraTick: CountPctFromMaxHealth(amount), a heal of the holder.
                    if(b.obsModHealthPct>0&&n.health<n.maxHealth) {
                        const uint32_t amount=npcHealingTaken(n,uint32_t(uint64_t(n.maxHealth)*uint32_t(b.obsModHealthPct)/100));
                        const uint32_t effective=std::min(amount,n.maxHealth-n.health);
                        n.health+=effective;
                        LocalCombatEvent event{0,b.casterGuid,n.guid,b.spellId,n.mapId,n.instanceId,amount,effective,0,LocalCombatEventKind::PeriodicHeal};
                        event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=2;event.positiveSpell=true;
                        emitCombatEvent(event,players);
                        smartFireEvents(n,kLocalSmartEventReceiveHeal,b.casterGuid,players,amount);
                    }
                    if(b.obsModPowerPct>0&&n.npcManaReady&&n.npcMaxMana&&n.npcMana<n.npcMaxMana) {
                        // AuraEffect::HandleObsModPowerAuraTick: amount % of the
                        // maximum mana (The Curator's Evocation 30254).
                        const uint32_t amount=uint32_t(uint64_t(n.npcMaxMana)*uint32_t(b.obsModPowerPct)/100);
                        n.npcMana=std::min(n.npcMaxMana,n.npcMana+amount);
                        LOG_INFO("[LOCAL_NPC_SPELL] obs-mod-power npc=",n.guid," spell=",b.spellId," amount=",amount," mana=",n.npcMana,"/",n.npcMaxMana);
                    }
                    // a quest tool's periodic trigger: the holder hears the triggered spell from the aura's caster.
                    if(b.periodicHitSpellId) {
                        const uint64_t holder=n.guid,caster=b.casterGuid;const uint32_t heard=b.periodicHitSpellId;
                        pendingPeriodicHits.push_back({holder,caster,heard,b.periodicCreateItemId,b.periodicKill});
                    }
                    // P14 not a channel's tick at its channel target (npcPeriodicTriggerAtChannel: the branch below casts it there).
                    const auto* tickAura=b.periodicTriggerSpellId?content->spell(b.spellId):nullptr;
                    const bool atChannel=tickAura&&tickAura->npcPeriodicTriggerAtChannel;
                    // P14 F5 kLocalNpcAbsorbCharges (spell_black_temple_spell_absorption_aura): the tick casts only with Chaotic Charges counted - the
                    // trigger's value x the charges (CastCustomSpell BasePoints0 = amount x GetAuraCount) - and spends them.
                    const bool chargeGated=b.periodicTriggerSpellId&&tickAura&&tickAura->npcAbsorbCharges;
                    const uint32_t chargeCount=chargeGated?b.absorbCharges:0u;
                    const int32_t chargeKeep=b.periodicTriggerValue;
                    if(chargeGated){
                        b.absorbCharges=0;
                        b.periodicTriggerValue=int32_t(std::min<int64_t>(2000000000,int64_t(chargeKeep>=0?chargeKeep:tickAura->npcPeriodicTriggerValue)*chargeCount));
                    }
                    if(!chargeGated||chargeCount) {
                    if(b.periodicTriggerSpellId)if(const auto* triggered=content->spell(b.periodicTriggerSpellId);!atChannel&&npcSpellUsable(triggered,1)&&npcPeriodicTriggerSelfHit(n,b,*triggered,players)){} // 4.1461 its own spell at itself
                    else if(b.periodicTriggerSpellId)if(const auto* triggered=content->spell(b.periodicTriggerSpellId);npcSpellUsable(triggered,1)&&triggered->npcTargetShape!=7&&triggered->npcTargetShape!=9) { // 3.14: a creature's own aura never casts harm on allies (4.1361 nor at itself)
                        // The aura target (the creature) casts the triggered spell around itself.
                        emitCombatEvent(localNpcSpellPhase(n,*triggered,LocalCombatEventKind::SpellCast,n.guid),players);
                        const auto* auraDef=content->spell(b.spellId);
                        const auto custom=npcTriggerWithValue(auraDef,*triggered,b.periodicTriggerValue); // 4.1461
                        // P14 kLocalNpcTickValueSteps (spell_black_temple_shadow_inferno_aura): SetAmount(GetAmount() + 500) after the cast.
                        if(auraDef&&auraDef->npcTickValueStep&&auraDef->npcPeriodicTriggerHasValue)
                            b.periodicTriggerValue=int32_t(std::min<int64_t>(1000000,int64_t(b.periodicTriggerValue>=0?b.periodicTriggerValue:auraDef->npcPeriodicTriggerValue)+auraDef->npcTickValueStep));
                        // a nested self buff (TARGET_UNIT_CASTER, positive) lands on the aura target itself, never its enemy.
                        uint64_t triggeredTarget=triggered->npcPositive&&triggered->npcTargetShape==1?n.guid:n.targetGuid;
                        // P14 npcPeriodicTriggerAtChannel (Penance 54518 -> 54520): the channeller's cast at its channel's target.
                        if(auraDef&&auraDef->npcPeriodicTriggerAtChannel&&b.casterGuid==n.guid)
                            triggeredTarget=n.npcChanneling&&localDisplaySpellId(n.npcCastingSpellId)==localDisplaySpellId(b.spellId)?n.npcCastTargetGuid:0; // a class id's creature variant too
                        npcSpellEffects(n,custom?*custom:*triggered,triggeredTarget,players,false,false,0,1);
                        emitCombatEvent(localNpcSpellPhase(n,*triggered,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
                    }
                    }
                    if(chargeGated)b.periodicTriggerValue=chargeKeep;
                    // the second periodic trigger of the same amplitude, in effect order (Dark Spin 30502's 30508).
                    if(b.periodicTriggerSpellId2&&!n.dead)if(const auto* second=content->spell(b.periodicTriggerSpellId2);npcSpellUsable(second,1)&&second->npcTargetShape!=7&&second->npcTargetShape!=9) {
                        emitCombatEvent(localNpcSpellPhase(n,*second,LocalCombatEventKind::SpellCast,n.guid),players);
                        npcSpellEffects(n,*second,n.targetGuid,players,false,false,0,1);
                        emitCombatEvent(localNpcSpellPhase(n,*second,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
                    }
                }
            }
        }
        return npcEraseBuffs(n,[](const auto& b){return !b.remainingMs&&!b.indefinite;})||changed;
    }
    // ---------------------------------------------------- 2.37 procs, shields
    /// SmartAI::DamageDealt (the DAMAGED_TARGET rows) and Unit::ProcSkillsAndAuras'
    /// DONE side for a hit the creature landed on a player: the proc type
    /// (PROC_FLAG_DONE_*) and PROC_FLAG_DONE_MAINHAND_ATTACK for a swing.
    void npcDealtDamage(LocalRealmNpc& n,LocalRealmPlayer& target,uint32_t damage,uint32_t procFlag,uint32_t schoolMask,const std::vector<LocalRealmPlayer*>& players,bool critical=false) {
        (void)schoolMask;
        if(damage)durabilityWearRoll(target); // 4.872 HIT TAKEN
        if(!npcDoneSideSuppressed) { // P14 a character's own strike carried as the creature's (npcHolderWeaponStrike)
        smartFireEvents(n,kLocalSmartEventDamagedTarget,target.guid,players,damage);
        npcProcBuffs(n,procFlag,&target,players,critical,damage>0); // 4.1727 PROC_SPELL_TYPE_DAMAGE on the DONE side too (a DAMAGE-typed proc such as Bloodthirst's 30475 on the spell's own hit)
        npcDamageHealProc(n,procFlag,damage,players); // 4.1454 spell_gen_vampiric_touch
        }
        // 3.15: the TAKEN side on the character (PROC_FLAG_TAKEN_MELEE_AUTO_ATTACK / TAKEN_SPELL_MELEE_DMG_CLASS).
        playerAuraMeleeProcs(target,(procFlag&0x4u?0x8u:0u)|(procFlag&0x10u?0x20u:0u),&n,players);
        // Aura::ConsumeProcCharges of the character's debuffs: the TAKEN
        // flag of the hit (each typed DONE flag's TAKEN twin is the next bit).
        playerDebuffChargesSpent(target,(procFlag&(0x4u|0x10u|0x40u|0x100u|0x1000u|0x10000u))<<1,schoolMask,&players,&n);
        // the seeds' damage-taken proc for a hit the character survives
        // (a periodic tick reaches them from the tick itself).
        if(!(procFlag&0x40000u)&&damage<target.health)playerSeedDamageTaken(target,damage,players);
        playerTakenDaze(target,procFlag,damage);
        // spell_dk_mark_of_blood: a damaging hit of the marked creature (its
        // ProcFlags 0x51154, SpellTypeMask DAMAGE) spends a charge, and the creature
        // casts 61607 at the unit it hit - HEAL_PCT of that unit's maximum health.
        if(procFlag&0x51154u)for(auto& b:n.npcBuffs) {
            if(!b.markOfBloodCharges||!b.remainingMs||target.dead||!target.health)continue;
            const auto* heal=content->spell(b.markOfBloodSpell);
            const uint32_t raw=uint32_t(uint64_t(target.maxHealth)*b.markOfBloodPct/100);
            const uint32_t amount=heal?localPlayerHealingTaken(target,*content,raw,*heal,false):raw;
            const uint32_t effective=std::min(healAbsorb(target,amount),target.maxHealth-target.health); // 4.1501
            target.health+=effective;
            LocalCombatEvent event{0,n.guid,target.guid,b.markOfBloodSpell,target.mapId,target.instanceId,amount,effective,0,LocalCombatEventKind::DirectHeal};
            event.schoolMask=1;event.attackType=LocalCombatAttackType::None;
            emitCombatEvent(event,players);
            if(!--b.markOfBloodCharges)b.remainingMs=0;
            LOG_INFO("[LOCAL_PROC] mark of blood npc=",n.guid," player=",target.guid," heal=",effective);
            break;
        }
    }
    /// 4.74 Aspect of the Cheetah: a direct hit the hunter takes (the TAKEN twin
    /// of the hit's typed DONE flag among the aura's ProcFlags; no periodic) procs
    /// the aura - a swing only when its damage was not nullified (createProcHitMask:
    /// NORMAL / CRITICAL without a full absorb or block), a spell on any hit - and
    /// HandleProcTriggerSpellAuraProc casts Dazed on the hunter, triggered.
    void playerTakenDaze(LocalRealmPlayer& p,uint32_t procFlag,uint32_t damage) {
        if(p.dead||!p.health)return;
        const uint32_t taken=(procFlag&(0x4u|0x10u|0x40u|0x100u|0x1000u|0x10000u))<<1;
        if(!taken||((procFlag&(0x4u|0x40u))&&!damage))return;
        for(const auto& a:p.statAuras) {
            if(!a.remainingMs||a.mapId!=p.mapId||a.instanceId!=p.instanceId)continue;
            const auto* d=content->spell(a.spellId);
            if(!d||!d->takenDazeSpell||!d->unsupportedReason.empty()||!(taken&0x222A8u))continue;
            const auto* child=content->spell(d->takenDazeSpell);
            if(!child||!child->unsupportedReason.empty()||!child->triggeredOnly)return;
            if(localApplyItemTriggeredAura(p,*content,*child))LOG_INFO("[LOCAL_PROC] daze player=",p.guid," aura=",d->id);
            return;
        }
        // the same proc of Aspect of the Pack's application on the member.
        for(const auto& a:p.areaAuras) {
            if(!a.effective||!(a.effectMask&2)||a.mapId!=p.mapId||a.instanceId!=p.instanceId)continue;
            const auto* d=content->spell(a.spellId);
            if(!d||!d->takenDazeSpell||!d->unsupportedReason.empty()||!(taken&0x222A8u))continue;
            const auto* child=content->spell(d->takenDazeSpell);
            if(!child||!child->unsupportedReason.empty()||!child->triggeredOnly)return;
            if(localApplyItemTriggeredAura(p,*content,*child))LOG_INFO("[LOCAL_PROC] daze player=",p.guid," aura=",d->id);
            return;
        }
    }
    /// 3.18 AuraEffect::CheckEffectProc / Aura::ConsumeProcCharges on a
    /// character's creature debuff with Spell.dbc charges: a typed direct hit
    /// taken of the debuff's school (spell_proc SchoolMask; 0 any) spends one,
    /// and the debuff ends with the last - Mark of Shadow's +1000 shadow damage
    /// taken lands on the hit that spends it (the damage is computed first).
    void playerDebuffChargesSpent(LocalRealmPlayer& p,uint32_t takenFlag,uint32_t schoolMask,const std::vector<LocalRealmPlayer*>* players=nullptr,LocalRealmNpc* other=nullptr) {
        if(!takenFlag)return;
        for(auto& a:npcPeriodic) {
            if(a.target!=p.guid||!a.remaining||!a.takenCharges||!(a.takenChargeFlags&takenFlag))continue;
            if(a.takenChargeSchool&&!(a.takenChargeSchool&schoolMask))continue;
            // P14 the proc's charge is the proc: HandleProcTriggerSpellAuraProc casts the trigger at the holder (Debilitating Spray 33731 -> 36254).
            if(const auto* ad=content->spell(a.spell);ad&&ad->npcPlayerProcSelfCastSpellId&&players&&a.takenCharges==1)npcPlayerSelfProc(p,a.spell,ad->npcPlayerProcSelfCastSpellId,a.caster,other,*players);
            if(!--a.takenCharges){a.remaining=0;npcAuraRemovalByCharges=true;npcAuraRemoved(a);npcAuraRemovalByCharges=false;LOG_INFO("[LOCAL_NPC_AURA] charges spent npc=",a.caster," spell=",a.spell," target=",p.guid);}
        }
    }
    /// 3.15 Unit::ProcSkillsAndAuras on a character carrying a creature's
    /// hostile proc aura (the decoder's playerProcTrigger): a melee hit taken
    /// or dealt rolls the aura's chance (Aura::CalcProcChance) and makes the
    /// character cast the trigger (HandleProcTriggerSpellAuraProc), whose entry
    /// heal reaches the nearest creature of its entries from the character
    /// (Shadow of Ebonroc: the tank's hits taken heal Ebonroc 25000).
    /// 3.17: the heals the character takes (PROC_FLAG_TAKEN_SPELL_NONE_/MAGIC_DMG_CLASS_POS,
    /// 0x8800) and the periodic ticks it takes (TAKEN_PERIODIC, 0x80000) proc the same way.
    void playerAuraMeleeProcs(LocalRealmPlayer& p,uint32_t typeMask,LocalRealmNpc* other,const std::vector<LocalRealmPlayer*>& players) {
        if(typeMask&0x8800u)npcHealTakenEnds(p); // 4.1435 a direct heal taken ends the heal-removal debuffs
        if(!typeMask||p.dead||!p.health||p.harmfulAuras.empty())return;
        struct Fired { uint32_t aura,trigger;uint64_t caster; };
        std::vector<Fired> fired,selfCasts,allyHarms; // 4.1435 selfCasts: npcPlayerProcSelfCastSpellId; P14 allyHarms: npcPlayerProcAllyHarmSpellId
        for(const auto& a:p.harmfulAuras) {
            const auto* d=content->spell(a.spellId);
            if(!d||!(d->npcPlayerProcTriggerSpellId||d->npcPlayerProcVictimHealSpellId||d->npcPlayerProcSelfCastSpellId||d->npcPlayerProcAllyHarmSpellId)||!(d->npcProcFlags&typeMask)||!a.remainingMs)continue;
            if(!d->npcProcChance||(d->npcProcChance<100&&meleeRoll(99)>=d->npcProcChance))continue;
            if(d->npcPlayerProcSelfCastSpellId){if(d->npcPlayerTakenCharges)continue; /* P14 spent with its charge: playerDebuffChargesSpent */selfCasts.push_back({a.spellId,d->npcPlayerProcSelfCastSpellId,a.casterGuid});continue;} // 4.1435
            if(d->npcPlayerProcAllyHarmSpellId){allyHarms.push_back({a.spellId,d->npcPlayerProcAllyHarmSpellId,a.casterGuid});continue;} // P14
            // a heal of the unit the character hit (the proc target of its dealt melee).
            if(d->npcPlayerProcVictimHealSpellId){if(other&&!other->dead){LocalSpellDefinition heal;heal.id=d->npcPlayerProcVictimHealSpellId;heal.schoolMask=d->schoolMask;
                const auto& lv=d->npcPlayerProcVictimHealLevels;int32_t level=int32_t(p.level);
                if(lv[0]&&level>lv[0])level=lv[0];else if(level<lv[1])level=lv[1];level-=lv[2];
                int32_t amount=std::max(0,int32_t(d->npcPlayerProcVictimHeal)+int32_t(float(level)*d->npcPlayerProcVictimHealPerLevel));
                if(d->npcPlayerProcVictimHealPct)amount=int32_t(uint64_t(other->maxHealth)*uint32_t(std::min<int32_t>(amount,100))/100u); // P14 Spell::EffectHealPct: CountPctFromMaxHealth
                LOG_INFO("[LOCAL_NPC_PROC] player=",p.guid," aura=",a.spellId," victim heal=",heal.id);npcEntryHealCreature(p.guid,*other,heal,uint32_t(amount),players);}continue;}
            fired.push_back({a.spellId,d->npcPlayerProcTriggerSpellId,a.casterGuid});
        }
        for(const auto& f:selfCasts)npcPlayerSelfProc(p,f.aura,f.trigger,f.caster,other,players); // 4.1435
        // P14 HandleProcTriggerSpellAuraProc: the character casts the trigger, school damage at TARGET_UNIT_SRC_AREA_ALLY - itself and
        // the characters around it (carried as the aura caster's damage, as the periodic harm-on-allies trigger).
        for(const auto& f:allyHarms) {
            const auto* triggered=content->spell(f.trigger);auto* caster=npc(f.caster);
            if(!triggered||!npcSpellUsable(triggered,1)||triggered->npcTargetShape!=7||!caster||caster->dead||p.dead||!p.health)continue;
            LOG_INFO("[LOCAL_NPC_PROC] player=",p.guid," aura=",f.aura," ally harm=",f.trigger);
            const float radius=triggered->npcAreaRadius+kLocalDefaultCombatReach;
            const uint32_t party=triggered->npcAllyParty?partyOf(p.guid):0;
            for(auto* ally:players) {
                if(!ally||ally->dead||!ally->health||ally->mapId!=p.mapId||ally->instanceId!=p.instanceId||ally->flight.active)continue;
                if(distance2(ally->x,ally->y,ally->z,p.x,p.y,p.z)>radius*radius)continue;
                if(triggered->npcAllyParty&&ally!=&p&&(!party||partyOf(ally->guid)!=party))continue;
                emitCombatEvent(localNpcSpellPhase(*caster,*triggered,LocalCombatEventKind::SpellCast,ally->guid),players);
                npcSpellEffectsOn(*caster,*triggered,*ally,players,false,false,0,1.f);
                emitCombatEvent(localNpcSpellPhase(*caster,*triggered,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
                if(caster->dead)break;
            }
        }
        for(const auto& f:fired) {
            const auto* triggered=content->spell(f.trigger);
            if(!triggered||!npcSpellUsable(triggered,1)||triggered->npcEntryHealEffect==255)continue;
            const auto* list=localNpcEntryHitDummies(triggered->id);if(!list)continue;
            auto* scale=npc(f.caster);if(!scale||scale->dead)scale=other;
            LOG_INFO("[LOCAL_NPC_PROC] player=",p.guid," aura=",f.aura," trigger=",f.trigger," caster=",f.caster);
            for(const auto& e:*list) {
                if(e.effect!=triggered->npcEntryHealEffect)continue;
                const auto candidate=[&](const LocalRealmNpc& m){return !m.dead&&m.health&&!m.npcDespawned&&m.mapId==p.mapId&&m.instanceId==p.instanceId&&!m.scriptActorId&&
                    std::find(e.entries.begin(),e.entries.end(),m.entry)!=e.entries.end();};
                std::vector<LocalRealmNpc*> own;
                if(e.mode==0){LocalRealmNpc* best=nullptr;float bestDist=e.yards;for(auto& m:npcs){if(!candidate(m))continue;const float dist=std::hypot(m.x-p.x,m.y-p.y);if(dist<bestDist){bestDist=dist;best=&m;}}if(best)own.push_back(best);}
                else for(auto& m:npcs)if(candidate(m)&&std::hypot(m.x-p.x,m.y-p.y)<=e.yards)own.push_back(&m);
                for(auto* m:own){const uint32_t amount=scale?uint32_t(std::max(0,npcEffectAmount(*scale,*triggered,triggered->npcEntryHeal))):uint32_t(std::max(0,triggered->npcEntryHeal.low));npcEntryHealCreature(p.guid,*m,*triggered,amount,players);}
            }
        }
    }
    /// The TAKEN side for a hit a player landed on the creature (Unit::DealDamage:
    /// SmartAI::DamageTaken's DAMAGED rows, then the TAKEN procs, PROC_FLAG_TAKEN_DAMAGE included).
    void npcTakenDamage(LocalRealmNpc& n,LocalRealmPlayer& attacker,uint32_t damage,uint32_t procFlag,const std::vector<LocalRealmPlayer*>& players,bool critical=false) {
        smartFireEvents(n,kLocalSmartEventDamaged,attacker.guid,players,damage);
        npcProcBuffs(n,procFlag|(damage?0x100000u:0u),&attacker,players,critical); // P14 a critical hit taken (PROC_HIT_CRITICAL: Infuriate 32885)
        // 3.15: the DONE side on the character. P14 the taken flag's DONE counterpart (Unit::ProcSkillsAndAuras' typeMaskActor,
        // Unit.cpp:12906): TAKEN_MELEE_AUTO_ATTACK 0x8 -> DONE 0x4, TAKEN_SPELL_MELEE_DMG_CLASS 0x20 -> 0x10, TAKEN_RANGED_AUTO_ATTACK
        // 0x80 -> 0x40, TAKEN_SPELL_RANGED_DMG_CLASS 0x200 -> 0x100, TAKEN_PERIODIC 0x80000 -> DONE_PERIODIC 0x10000 (the earlier
        // procFlag&0x14 read the taken bits as done ones and passed none).
        playerAuraMeleeProcs(attacker,(procFlag&0x8u?0x4u:0u)|(procFlag&0x20u?0x10u:0u)|(procFlag&0x80u?0x40u:0u)|(procFlag&0x200u?0x100u:0u)|
                                      (procFlag&0x80000u?0x10000u:0u),&n,players);
    }
    /// Unit::ProcSkillsAndAuras -> TriggerAurasProcOnEvent for the creature's
    /// PROC_TRIGGER_SPELL / PROC_TRIGGER_DAMAGE buffs: a buff whose proc flags
    /// meet the event rolls its chance (Aura::CalcProcChance: Spell.dbc
    /// ProcChance), spends a charge (ConsumeProcCharges removes the aura at
    /// none), then casts its trigger at the other party of the event
    /// (AuraEffect::HandleProcTriggerSpellAuraProc) or deals its amount of the
    /// aura's school to it (HandleProcTriggerDamageAuraProc).
    void npcProcBuffs(LocalRealmNpc& n,uint32_t typeMask,LocalRealmPlayer* other,const std::vector<LocalRealmPlayer*>& players,bool critical=false,bool dealtDamage=false,uint32_t hitResult=0) {
        if(n.dead||!n.health||n.npcBuffs.empty()||!typeMask)return;
        struct Fired { uint32_t auraSpell,trigger,damage;uint8_t school; };
        std::vector<Fired> fired;
        for(auto& b:n.npcBuffs) {
            // a DAMAGE type mask: without damage only the auto attacks and kills reach it.
            const uint32_t eventMask=b.procDamageOnly&&!(typeMask&0x100000u)&&!dealtDamage?(typeMask&0xcfu):typeMask; // 4.1727 dealtDamage: the DONE side's damage
            if(!(b.remainingMs||b.indefinite)||!(b.procFlags&eventMask)||(!b.procSpellId&&!b.procDamage))continue;
            // spell_gargolmar_retalliation's CheckProc: the attacker is in front (isInFront, M_PI).
            if(b.procFrontOnly&&(!other||!localHasInArcPi(n.x,n.y,n.orientation,other->x,other->y)))continue;
            if(b.procCriticalOnly&&!critical)continue; // 4.1325 SpellMgr::CanSpellTriggerProcOnEvent's HitMask
            if(b.procHitMask&&!(b.procHitMask&hitResult))continue; // P14 the taken event's hit result (PROC_HIT_PARRY): a hit without one never matches
            // Aura::IsProcOnCooldown, then AddProcCooldown at a proc that fires.
            if(b.procCooldownMs&&authorityClockMs<b.procReadyAtMs)continue;
            if(b.procPpmMilli) {
                // Aura::CalcProcChance: Unit::GetPPMProcChance(GetAttackTime(BASE_ATTACK), PPM) - the hasted attack time
                // in ms x PPM / 600 percent, rolled as roll_chance_f (hundredths here).
                const double chance=double(npcAttackSeconds(n)*npcMeleeHasteMultiplier(n))*1000.0*double(b.procPpmMilli)/1000.0/600.0;
                if(double(meleeRoll(9999))>=chance*100.0)continue;
            } else
            if(!b.procChance||(b.procChance<100&&meleeRoll(99)>=b.procChance))continue;
            if(b.procCooldownMs)b.procReadyAtMs=authorityClockMs+b.procCooldownMs;
            fired.push_back({b.spellId,b.procSpellId,b.procDamage,b.procSchool});
            if(b.procCharges&&!--b.procCharges){b.remainingMs=0;b.indefinite=false;}
        }
        if(fired.empty())return;
        npcEraseBuffs(n,[](const auto& b){return !b.remainingMs&&!b.indefinite;});
        for(const auto& f:fired) {
            if(n.dead)break;
            LOG_INFO("[LOCAL_NPC_PROC] npc=",n.guid," aura=",f.auraSpell," trigger=",f.trigger," damage=",f.damage," target=",other?other->guid:0);
            if(f.trigger) {
                const auto* triggered=content->spell(f.trigger);
                if(!npcSpellUsable(triggered,1))continue;
                const uint64_t at=triggered->npcPositive||!other?n.guid:other->guid;
                emitCombatEvent(localNpcSpellPhase(n,*triggered,LocalCombatEventKind::SpellCast,at),players);
                bool tMissed=false,tReflected=false;uint8_t tMelee=0;
                if(other&&triggered->npcTargetShape==0&&!triggered->npcPositive) {
                    tReflected=triggered->sourceDamageClass<=1&&triggered->damage&&npcSpellReflects(n,*other,*triggered,players);
                    tMissed=triggered->sourceDamageClass==1&&!tReflected&&npcSpellMisses(n,*other,*triggered);
                    tMelee=triggered->sourceDamageClass>=2?uint8_t(uint8_t(npcRollMeleeSpell(n,*other,*triggered))+1):0;
                }
                npcSpellEffects(n,*triggered,at,players,tReflected,tMissed,tMelee,1);
                emitCombatEvent(localNpcSpellPhase(n,*triggered,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
            } else if(f.damage&&other&&!other->dead)npcAuraDamage(n,*other,f.auraSpell,f.school?f.school:1u,f.damage,players,false);
        }
    }
    /// Unit::DealMeleeDamage's SPELL_AURA_DAMAGE_SHIELD loop on a creature a
    /// player's swing damaged: each shield rolls the magic hit result against
    /// the attacker and deals its amount of its school (no bonus, no absorb).
    void npcDamageShields(LocalRealmNpc& n,LocalRealmPlayer& attacker,const std::vector<LocalRealmPlayer*>& players) {
        if(n.dead||attacker.dead||!attacker.health)return;
        struct Shield { uint32_t spell,amount;uint8_t school; };
        std::vector<Shield> shields;
        for(const auto& b:n.npcBuffs)if((b.remainingMs||b.indefinite)&&b.damageShield)shields.push_back({b.spellId,b.damageShield,b.damageShieldSchool});
        for(const auto& sh:shields) {
            if(attacker.dead)break;
            if(const auto* d=content->spell(sh.spell);d&&npcSpellMisses(n,attacker,*d)) {
                LocalCombatEvent miss{0,n.guid,attacker.guid,sh.spell,n.mapId,n.instanceId,0,0,0,LocalCombatEventKind::SpellDamage};
                miss.outcome=npcMissOutcome;miss.attackType=LocalCombatAttackType::Magic;miss.spellTypeMask=4;
                emitCombatEvent(miss,players);continue;
            }
            npcAuraDamage(n,attacker,sh.spell,sh.school?sh.school:1u,sh.amount,players,true);
        }
    }
    /// School damage of a creature aura on a player outside a cast: a proc
    /// damage aura (SpellDamageBonusTaken, then absorb) or a damage shield
    /// (Unit::DealDamage straight: neither taken bonus nor absorb).
    /// soloScalable false: an instant kill (the target's whole health) or an amount already scaled at its source, which
    /// Solo-Balance's instance factor must not shrink (local_solo_balance.hpp).
    void npcAuraDamage(LocalRealmNpc& n,LocalRealmPlayer& target,uint32_t spellId,uint32_t schoolMask,uint32_t raw,const std::vector<LocalRealmPlayer*>& players,bool shield,
                       bool soloScalable=true) {
        if(target.dead||!target.health||!raw||target.mapId!=n.mapId||target.instanceId!=n.instanceId)return;
        if(soloScalable&&!soloUnscaledHits)raw=soloInstanceDamage(n,raw); // Solo-Balance instance factor (own value)
        const uint32_t attempted=shield?std::min(raw,1000000u):localFormDamage(target,playerSpellDamageTaken(target,std::min(raw,1000000u),schoolMask,content->spell(spellId),false,true),true); // 4.24
        // a proc damage aura's hit resists like any spell hit; a damage shield deals straight.
        const uint32_t resisted=shield?0u:playerPartialResist(target,n.level,attempted,schoolMask,content->spell(spellId));
        const uint32_t damage=shield?attempted:absorbPlayerDamage(target,attempted-resisted,schoolMask);
        stats(target,*content,false);
        const uint32_t effective=std::min(damage,target.health);
        npcBreakControlsOnDamage(target,content->spell(spellId),damage);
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
        } else {
            target.health-=damage;
            if(damage)localRewardRage(target,damage,0,false); // 4.54
        }
        LocalCombatEvent event{0,n.guid,target.guid,spellId,target.mapId,target.instanceId,attempted,effective,attempted-resisted-damage,LocalCombatEventKind::SpellDamage,target.dead};
        event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=1;event.schoolMask=schoolMask;event.resisted=resisted;
        emitCombatEvent(event,players);
        LOG_INFO("[LOCAL_NPC_AURA] ",shield?"shield":"proc"," npc=",n.guid," spell=",spellId," target=",target.guid," damage=",damage);
    }
    /// SCHOOL_ABSORB on the creature (Unit::CalcAbsorbResist): its absorb
    /// buffs of the school take the damage first; an exhausted one ends.
    /// P14 then SPELL_AURA_SPLIT_DAMAGE_PCT (attacker / sourceSpell: who dealt the hit with which spell, for the share's own hit).
    uint32_t npcAbsorbDamage(LocalRealmNpc& n,uint32_t damage,uint32_t schoolMask,uint32_t& absorbed,uint32_t ignorePct=0,uint64_t attacker=0,uint32_t sourceSpell=0) {
        absorbed=0;
        if(!damage||n.npcBuffs.empty())return damage;
        for(auto& b:n.npcBuffs) {
            if(!damage)break;
            if(!(b.remainingMs||b.indefinite)||!b.absorbRemaining||!(b.absorbSchool&schoolMask))continue;
            uint32_t take=std::min(damage,b.absorbRemaining);
            // Unit::CalcAbsorbResist: AddPct(tempAbsorb, -the attacker's MOD_TARGET_ABSORB_SCHOOL).
            if(ignorePct)take=uint32_t(float(take)+float(take)*-float(std::min<uint32_t>(ignorePct,100))/100.f);
            // a MANA_SHIELD: ModifyPower(POWER_MANA, -take * multiplier); the absorb shrinks to the mana taken.
            if(b.manaShieldMultiplier>0&&take) {
                const uint32_t want=uint32_t(std::min(1e9f,float(take)*b.manaShieldMultiplier));
                const uint32_t mana=n.npcManaReady?n.npcMana:0u,paid=std::min(want,mana);
                n.npcMana-=paid;
                take=want?uint32_t(uint64_t(take)*paid/want):take;
            }
            b.absorbRemaining-=take;damage-=take;absorbed+=take;
            // mechanism kind 4 (spell_shield_of_bones_aura's AfterEffectAbsorb): once the sum reaches the threshold
            // the aura's caster casts the spell (npcAbsorbSpentCastsFlush), once per aura.
            if(b.absorbCounts&&take&&b.absorbCharges<1000u)++b.absorbCharges; // P14 F5 PROC_HIT_ABSORB's Chaotic Charge 41033 (one per absorbed hit)
            if(b.absorbSpentCast&&take){b.absorbedTotal+=take;if(b.absorbedTotal>=b.absorbSpentThreshold){npcAbsorbSpentCasts.push_back({b.casterGuid,b.absorbSpentCast});b.absorbSpentCast=0;}}
            if(!b.absorbRemaining){b.remainingMs=0;b.indefinite=false;}
        }
        // P14 Unit::CalcAbsorbResist's split damage auras (`!Splited`: not for a share itself, npcSplitDealing): for each
        // SPLIT_DAMAGE_PCT of the hit's school whose caster is in the world, alive and not the holder, CalculatePct(damage,
        // amount) (at most the damage) is absorbed from the holder's hit and dealt to the caster (npcSplitDamageFlush).
        if(damage&&!npcSplitDealing)for(const auto& b:n.npcBuffs) {
            if(!damage)break;
            if(!(b.remainingMs||b.indefinite)||!b.splitPct||!(b.splitSchool&schoolMask)||!b.casterGuid||b.casterGuid==n.guid)continue;
            // (the caster a creature - Shared Bonds - or a character: Soulbind's 36141, the character's cast at the creature)
            if(const auto* caster=npc(b.casterGuid)) {
                if(caster->dead||!caster->health||caster->npcDespawned||caster->mapId!=n.mapId||caster->instanceId!=n.instanceId)continue;
            } else {
                const auto* bound=tickPlayers?player(b.casterGuid,*tickPlayers):nullptr;
                if(!bound||bound->dead||!bound->health||bound->mapId!=n.mapId||bound->instanceId!=n.instanceId)continue;
            }
            const uint32_t split=std::min(damage,uint32_t(uint64_t(damage)*b.splitPct/100u));
            damage-=split;absorbed+=split;
            if(split&&npcSplitDamages.size()<64)npcSplitDamages.push_back({attacker,b.casterGuid,b.spellId,sourceSpell,split,uint8_t(schoolMask&127u)});
        }
        if(absorbed)npcEraseBuffs(n,[](const auto& b){return !b.remainingMs&&!b.indefinite;});
        return damage;
    }
    /// The cast bar, missile, or channel of the creature (Spell::update).
    /// Returns true when the creature is held (a cast bar or channel runs).
    bool npcCastUpdate(LocalRealmNpc& n,const LocalNpcDefinition& def,uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players,bool silenced,bool stunned,bool& changed) {
        if(!n.npcCastingSpellId)return false;
        const auto* spell=content->spell(n.npcCastingSpellId);
        if(!npcSpellUsable(spell)||(stunned&&(localNpcStunnedByOther(n)||(npcRawUnitFlags(n)&kLocalUnitFlagStunned)))){npcCancelChannelOrCast(n);changed=true;return false;} // 3.11: not by the channel's own stun (the raw flags: a script's UNIT_FLAG_STUNNED, not the buff's)
        // AuraEffect::HandleAuraModSilence: a silence interrupts a cast bar or
        // channel whose spell carries SPELL_PREVENTION_TYPE_SILENCE; a missile
        // already in flight is not a cast any more.
        if((!n.npcSpellLaunched||n.npcChanneling)&&silenced&&spell->preventionType==kLocalPreventionSilence) {
            LOG_INFO("[LOCAL_NPC_SPELL] cancel npc=",n.guid," spell=",n.npcCastingSpellId," reason=silenced");
            npcCancelChannelOrCast(n);changed=true;return false;
        }
        auto* recipient=player(n.npcCastTargetGuid,players);
        auto* creatureTarget=recipient?nullptr:npc(n.npcCastTargetGuid);
        const auto* petTarget=recipient||creatureTarget?nullptr:pet(n.npcCastTargetGuid); // 4.1074
        // 2.40: a utility spell (kill credit, item creation) lands on a friendly
        // player too - a gossip's reward cast by a creature the player cannot attack.
        // 2.90: a friendly spell whose jump needs the enemy target (TARGET_UNIT_TARGET_ENEMY,
        // TARGET_DEST_TARGET_ENEMY: Spell::CheckExplicitTarget) keeps a hostile one.
        const bool wantsEnemy=!spell->npcPositive||npcNeedsEnemyTarget(*spell);
        const bool targetValid=recipient?(!recipient->dead&&recipient->health&&(spell->npcUtility||npcCanAttack(*recipient,n)==wantsEnemy)&&
            (n.npcSpellLaunched||spell->npcTargetShape!=0||npcSpellRange(n,def,*recipient,*spell)==0)):
            (creatureTarget?!creatureTarget->dead:petTarget?!petTarget->dead&&petTarget->health&&petTarget->mapId==n.mapId:true);
        if(n.npcChanneling) {
            // Spell::update for a channel (UpdateChanneledTargetList): the
            // target must stay alive and, for an explicit target, within range
            // with the channel's aura; the aura's ticks are its effect. 2.41: a
            // channel at the creature itself or a creature target holds while
            // that creature lives and carries the buff (a cosmetic channel
            // without an aura holds for the duration); a permanent channel
            // never runs out.
            const float reach=spell->range+localCreatureCombatReach(&def)+kLocalDefaultCombatReach+5.f;
            bool held;
            // Spell::UpdateChanneledTargetList: a ground aura channel has
            // no unit target to keep (m_channelTargetEffectMask 0).
            if(spell->npcGroundAura&&!spell->damage)held=true;
            else if(recipient)held=!recipient->dead&&recipient->health&&recipient->mapId==n.mapId&&distance2(*recipient,n)<=reach*reach&&
                (spell->npcChannelPermanent||!npcSpellUnitAura(*spell)||npcDebuffPresent(n.npcCastTargetGuid,spell->id)||
                 // P14 a channel ticking its own aura at the channel target (npcPeriodicTriggerAtChannel: Penance 54518): the caster's aura
                 // holds it (UpdateChanneledTargetList's caster entry; the target's DUMMY aura is not carried - NOT kept: its dispel).
                 (spell->npcPeriodicTriggerAtChannel&&npcBuffPresent(n,spell->id)));
            else if(creatureTarget)held=!creatureTarget->dead&&!creatureTarget->npcUnsummoned&&(creatureTarget==&n||distance2(n.x,n.y,n.z,creatureTarget->x,creatureTarget->y,creatureTarget->z)<=reach*reach)&&
                (spell->npcChannelPermanent||!npcSpellUnitAura(*spell)||npcBuffPresent(*creatureTarget,spell->id));
            else if(petTarget)held=!petTarget->dead&&petTarget->mapId==n.mapId&&distance2(n.x,n.y,n.z,petTarget->x,petTarget->y,petTarget->z)<=reach*reach; // 4.1074
            else held=false;
            // a chained channel (Spell::UpdateChanneledTargetList) holds while any chain target keeps its aura alive
            // and within reach, not only the explicit target.
            if(!held&&spell->npcChainTargets>1&&npcSpellUnitAura(*spell))
                for(const auto& a:npcPeriodic)if(a.caster==n.guid&&a.spell==spell->id)
                    if(const auto* t=player(a.target,players);t&&!t->dead&&t->health&&t->mapId==n.mapId&&distance2(*t,n)<=reach*reach){held=true;break;}
            if(!held){npcCancelChannelOrCast(n,false);changed=true;return false;} // P20 finish(), no SendInterrupted
            if(!spell->npcChannelPermanent) {
                n.npcChannelRemainingMs-=std::min(n.npcChannelRemainingMs,elapsedMs);changed=true;
                if(!n.npcChannelRemainingMs){n.npcChanneling=false;localCancelNpcSpellCast(n);return false;}
            }
            return true;
        }
        if(!n.npcSpellReflectReturn&&!targetValid) {
            LOG_INFO("[LOCAL_NPC_SPELL] cancel npc=",n.guid," spell=",n.npcCastingSpellId," target=",n.npcCastTargetGuid," reason=target-invalid");
            npcCastInterrupted(n);localCancelNpcSpellCast(n);changed=true;return false;
        }
        const auto overdueMs=elapsedMs>n.npcCastRemainingMs?elapsedMs-n.npcCastRemainingMs:0;
        n.npcCastRemainingMs-=std::min(n.npcCastRemainingMs,elapsedMs);changed=true;
        if(n.npcCastRemainingMs)return !n.npcSpellLaunched; // Cast bars stop movement and melee; missiles do not.
        if(n.npcSpellLaunched) {
            if(n.npcSpellReflected&&!n.npcSpellReflectReturn&&recipient) {
                npcSpellReflectEvent(n,*recipient,*spell,players);
                n.npcSpellReflectReturn=true;n.npcCastRemainingMs=n.npcSpellReturnMs-std::min(n.npcSpellReturnMs,overdueMs);
                if(!n.npcCastRemainingMs)npcSpellImpactAll(n,players);
            } else npcSpellImpactAll(n,players);
        } else npcSpellLaunch(n,players);
        return n.npcCastingSpellId&&(!n.npcSpellLaunched||n.npcChanneling);
    }
    /// P15 spell_pilgrims_bounty_turkey_tracker (pilgrims_bounty.cpp): Turkey Tracker 62014's SCRIPT_EFFECT on the hit
    /// character reads its own Turkey Tracker DUMMY aura (StackAmount 40, 30 s, each stack refreshing it). At 10 / 20 / 30 / 40
    /// stacks the character whispers a milestone (the text is not kept); at 40 it casts Turkinator Credit 62021 at itself
    /// (ACHIEVEMENT_CRITERIA_TYPE_CAST_SPELL: Turkinator 3578) and the aura goes. Not kept: the aura's display on the character.
    static constexpr uint32_t kLocalSinisterReflectionClone=45785u; // P14 F5
    static constexpr uint32_t kLocalTurkeyTrackerSpell=62014u,kLocalTurkinatorCredit=62021u,kLocalTurkeyTrackerMs=30000u;
    static constexpr uint8_t kLocalTurkeyTrackerStacks=40u;
    struct TurkeyTracker{uint8_t stacks=0;uint64_t endsMs=0;};
    std::unordered_map<uint64_t,TurkeyTracker> turkeyTrackers;
    void turkeyTrackerHit(LocalRealmPlayer& p) {
        auto& t=turkeyTrackers[p.guid];
        if(t.stacks&&authorityClockMs>=t.endsMs)t.stacks=0; // the aura ran out
        t.stacks=uint8_t(std::min<int>(kLocalTurkeyTrackerStacks,t.stacks+1));t.endsMs=authorityClockMs+kLocalTurkeyTrackerMs;
        LOG_INFO("[LOCAL_HOLIDAY] turkey tracker player=",p.guid," stacks=",unsigned(t.stacks));
        if(t.stacks<kLocalTurkeyTrackerStacks)return;
        turkeyTrackers.erase(p.guid);
        achievementEvent(p,LocalAchievementType::CastSpell,kLocalTurkinatorCredit);
    }
    /// Creature::CallForHelp(radius): every free same-faction creature within
    /// the radius that can attack the caller's victim engages it at once.
    void smartCallForHelp(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
        if(!(n.smartCallForHelpRange>0))return;
        const float radius=n.smartCallForHelpRange;const bool emote=n.smartCallForHelpEmote;
        n.smartCallForHelpRange=0;n.smartCallForHelpEmote=false;
        auto* victim=player(n.targetGuid,players);
        if(!victim||victim->dead)return;
        for(auto& m:npcs) {
            if(&m==&n||m.dead||!m.health||m.mapId!=n.mapId||m.instanceId!=n.instanceId||m.targetGuid||m.scriptActorId||m.escortOwner||m.vehicleId||m.transportEntry)continue;
            if(std::any_of(m.threat.begin(),m.threat.end(),[](const auto& e){return e.guid!=0;}))continue;
            if(!npcFriendly(n,m)||!npcCanAttack(*victim,m))continue;
            if(distance2(n.x,n.y,n.z,m.x,m.y,m.z)>radius*radius)continue;
            addThreat(m,victim->guid,1);m.targetGuid=victim->guid;
        }
        if(emote)for(const auto* viewer:players) {
            if(!viewer||viewer->mapId!=n.mapId||viewer->instanceId!=n.instanceId)continue;
            const float dx=viewer->x-n.x,dy=viewer->y-n.y,dz=viewer->z-n.z;
            if(!std::isfinite(dx+dy+dz)||dx*dx+dy*dy+dz*dz>25.f*25.f)continue;
            appendNpcDialogue(n.guid,*viewer,n.mapId,n.instanceId,n.name+" calls for help!",kLocalChatMonsterEmote);
        }
    }
