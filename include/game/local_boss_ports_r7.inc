// boss ports, round 7: the Karazhan Servant Quarters (Hyakiss, Shadikith, Rokad), Prince Malchezaar with his
// Netherspite Infernals and axes.

// ---------------------------------------------------------------- 4.1514 Karazhan: the Servant Quarters

// port 16179 boss_servant_quarters EasternKingdoms/Karazhan/boss_servant_quarters.cpp
// port 16180 boss_servant_quarters EasternKingdoms/Karazhan/boss_servant_quarters.cpp
// port 16181 boss_servant_quarters EasternKingdoms/Karazhan/boss_servant_quarters.cpp
/// 4.1514 boss_servant_quarters (BossAI, DATA_SERVANT_QUARTERS - Reset, JustEngagedWith and JustDied are overridden without the
/// BossAI calls, so no boss state is ever set): Hyakiss the Lurker sneaks (22766) at each reset; engaged, Acidic Fang on the
/// tank at 5 s (12-18 s) and Hyakiss' Web at a random character within 30 yd at 9 s (15 s). Shadikith the Glider: Sonic Burst
/// at 4 s (12-18 s), Wing Buffet at 7 s (12-18 s), Dive at the nearest character within 40 yd at 10 s (20 s) - the charge's
/// MovementInform(EVENT_CHARGE) then Fear on his victim 1 ms later. Rokad the Ravager: Ravage on the tank at 3 s (10.5 s).
/// Deviations: Wing Buffet (29905: the knockback around him with a cone in one spell) is refused and not cast; the creature
/// charge here is an instant move without a MovementInform, so the Fear follows once Dive's cast has ended.
struct PortServantQuarters : LocalCreatureAI {
    enum : uint32_t { kHyakiss=16179, kShadikith=16180, kSneak=22766, kAcidicFang=29901, kHyakissWeb=29896, kDive=29903,
                      kSonicBurst=29904, kFear=29321, kRavage=29906 };
    bool fearPending=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {scheduler.cancelAll();fearPending=false;if(me().entry==kHyakiss)doCastSelf(kSneak,true);}
    void justEngagedWith(uint64_t) override {
        if(me().entry==kHyakiss) {
            scheduler.schedule(5000,[this](LocalTaskContext& c){doCastVictim(kAcidicFang);c.repeat(12000,18000);})
                     .schedule(9000,[this](LocalTaskContext& c){doCastRandomTarget(kHyakissWeb,0,30.f);c.repeat(15000);});
        } else if(me().entry==kShadikith) {
            scheduler.schedule(4000,[this](LocalTaskContext& c){doCastSelf(kSonicBurst);c.repeat(12000,18000);})
                     .schedule(7000,[this](LocalTaskContext& c){
                         // DoCastSelf(SPELL_WING_BUFFET): refused (knockback with a cone), not cast
                         c.repeat(12000,18000);})
                     .schedule(10000,[this](LocalTaskContext& c){
                         // SelectTarget(MinDistance, 0, RangeSelector(me, 40, false, true)): the nearest character within 40 yd
                         if(const uint64_t t=selectTarget(Select::MinDistance,0,40.f,true);t&&castSpell(t,kDive))fearPending=true;
                         c.repeat(20000);});
        } else {
            scheduler.schedule(3000,[this](LocalTaskContext& c){doCastVictim(kRavage);c.repeat(10500);});
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        if(fearPending){fearPending=false;doCastVictim(kFear);return;} // MovementInform(POINT_MOTION_TYPE, EVENT_CHARGE)
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1514 Karazhan: Prince Malchezaar

// port 15690 boss_malchezaar EasternKingdoms/Karazhan/boss_prince_malchezaar.cpp
/// 4.1514 boss_malchezaar (BossAI, DATA_MALCHEZAAR). Phase one: engaged, his line; Enfeeble around him at 30 s (30 s) - the
/// enemies hit (spell_malchezaar_enfeeble: his victim left out, at most five) keep their health, set to 1, and get it back 9 s
/// later if alive; Shadow Nova at 35.5 s (30 s); Shadow Word: Pain on the tank at 20 s (20 s); an infernal every 45 s from
/// 40 s while an Infernal Target (17644) within 100 yd is free - his line, a Netherspite Infernal (17646, TEMPSUMMON_TIMED_
/// DESPAWN 3 min) at a random free target, that target free again 3 minutes later. At 60 %: his line, Equip Axes and the
/// Thrash aura, Sunder Armor on the tank at 5-10 s (repeat), the Shadow Word: Pain on the tank ended. At 30 %: Thrash ended,
/// his line, his axes (Malchezaar's Axe 17650, TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT 10 s), Amplify Damage at a random
/// character at 20-30 s (repeat), Shadow Word: Pain at a random character at 20 s (repeat), Enfeeble ended, the infernals
/// every 15 s. Slay and death lines.
/// Deviations: the relay chain (Infernal Relay 30834 between the two relays, 33814 at the infernal) is not cast - the
/// infernal is summoned by Malchezaar at the target and shown at once (no invisible model before the relay's hit) with its
/// template faction; the weapon equipment and dual wield (SetEquipmentSlots, SetCanDualWield, the off-hand attack time) are
/// not carried; Enfeeble's health restore sets the stored value even above a changed maximum.
struct PortMalchezaar : LocalBossAI {
    enum : uint32_t { kEnfeeble=30843, kShadowNova=30852, kShadowWordPain=30854, kThrash=12787, kSunderArmor=30901,
                      kEquipAxes=30857, kAmplifyDamage=39095, kInfernal=17646, kAxe=17650, kInfernalTarget=17644 };
    enum : uint8_t { kSayAggro=0, kSayAxeToss1=1, kSayAxeToss2=2, kSaySlay=6, kSaySummon=7, kSayDeath=8 };
    enum : uint32_t { kGroupEnfeeble=1, kGroupShadowWordPain=3 };
    uint8_t phase=1;
    std::vector<uint64_t> infernalTargets;
    std::map<uint64_t,uint32_t> enfeebleTargets;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        phase=1;infernalTargets.clear();enfeebleTargets.clear();
        _reset();
        scheduleHealthCheck({60},[this]{
            interruptNonMeleeSpells();
            phase=2;
            doCastSelf(kEquipAxes);
            talk(kSayAxeToss1);
            doCastSelf(kThrash,true);
            scheduler.schedule(5000,10000,[this](LocalTaskContext& c){doCastVictim(kSunderArmor);c.repeat();});
            scheduler.cancelGroup(kGroupShadowWordPain);
        });
        scheduleHealthCheck({30},[this]{
            removeAurasDueToSpell(kThrash);
            talk(kSayAxeToss2);
            phase=3;
            summon(kAxe,me().x,me().y,me().z,0.f,kLocalSummonTimedOutOfCombat,10000);
            scheduler.schedule(20000,30000,[this](LocalTaskContext& c){
                doCastRandomTarget(kAmplifyDamage,0,0.f,true,false,false);c.repeat();
            }).schedule(20000,[this](LocalTaskContext& c){
                doCastRandomTarget(kShadowWordPain);c.setGroup(kGroupShadowWordPain);c.repeat();
            });
            scheduler.cancelGroup(kGroupEnfeeble);
        });
    }
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        _justEngagedWith();
        infernalTargets.clear();
        for(auto* t:creaturesWithEntryInRange(kInfernalTarget,100.f))infernalTargets.push_back(t->guid);
        scheduler.schedule(30000,[this](LocalTaskContext& c){
            enfeebleTargets.clear();
            doCastAOE(kEnfeeble);
            scheduler.schedule(9000,[this](LocalTaskContext&){enfeebleResetHealth();});
            c.setGroup(kGroupEnfeeble);c.repeat();
        }).schedule(35500,[this](LocalTaskContext& c){
            doCastAOE(kShadowNova);c.repeat(30000);
        }).schedule(40000,[this](LocalTaskContext& c){
            if(!infernalTargets.empty()) {
                talk(kSaySummon);
                const size_t index=urand(0,uint32_t(infernalTargets.size()-1));
                const uint64_t target=infernalTargets[index];
                infernalTargets.erase(infernalTargets.begin()+std::ptrdiff_t(index));
                if(auto* t=creatureUnit(target))summon(kInfernal,t->x,t->y,t->z,t->orientation,kLocalSummonTimed,180000);
                scheduler.schedule(180000,[this,target](LocalTaskContext&){infernalTargets.push_back(target);});
            }
            c.repeat(phase==3?15000:45000);
        }).schedule(20000,[this](LocalTaskContext& c){
            doCastVictim(kShadowWordPain);c.setGroup(kGroupShadowWordPain);c.repeat();
        });
    }
    void spellHitTarget(uint64_t target,uint32_t spell) override {
        if(spell!=kEnfeeble)return;
        if(auto* p=playerUnit(target);p&&!p->dead){enfeebleTargets[target]=p->health;p->health=1;}
    }
    void enfeebleResetHealth() {
        for(const auto& [guid,health]:enfeebleTargets)
            if(auto* p=playerUnit(guid);p&&!p->dead)p->health=std::max<uint32_t>(1,health);
    }
};

// port 17646 npc_netherspite_infernal EasternKingdoms/Karazhan/boss_prince_malchezaar.cpp
/// 4.1514 npc_netherspite_infernal: no engage and no line-of-sight aggro, rooted; the relay's hit makes it unselectable and
/// starts Hellfire on itself 4 s later; it takes no damage; a kill counts as its summoner's (Malchezaar's slay line).
/// Deviation: the relay's hit (33814) is not cast - its reaction runs when the infernal is summoned.
struct PortNetherspiteInfernal : LocalCreatureAI {
    enum : uint32_t { kHellfire=30859 };
    using LocalCreatureAI::LocalCreatureAI;
    void isSummonedBy(uint64_t) override {
        setCombatMovement(false);setReactState(0); // SetControlled(true, UNIT_STATE_ROOT); MoveInLineOfSight empty
        setUnitFlag(kLocalUnitFlagNotSelectable,true);
        scheduler.schedule(4000,[this](LocalTaskContext&){doCastSelf(kHellfire);});
    }
    void damageTaken(uint64_t,uint32_t& damage) override {damage=0;}
    void killedUnit(uint64_t who) override {
        if(auto* s=creatureUnit(me().npcSummoner))if(auto* ai=g.creatureAI(*s))ai->killedUnit(who);
    }
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
};

// port 17650 npc_malchezaar_axe EasternKingdoms/Karazhan/boss_prince_malchezaar.cpp
/// 4.1514 npc_malchezaar_axe: unselectable; engaged, the zone in combat and every 7.5-20 s (from 7.5 s) its victim's threat
/// wiped and a random character within 100 yd given 1 000 000 threat; melee.
struct PortMalchezaarAxe : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setUnitFlag(kLocalUnitFlagNotSelectable,true);}
    void isSummonedBy(uint64_t) override {setUnitFlag(kLocalUnitFlagNotSelectable,true);doZoneInCombat();}
    void justEngagedWith(uint64_t) override {
        doZoneInCombat();
        scheduler.schedule(7500,[this](LocalTaskContext& c){
            if(const uint64_t t=selectTarget(Select::Random,0,100.f,true)) {
                if(victim())modifyThreatByPercent(victim(),-100);
                addThreat(t,1000000);
            }
            c.repeat(7500,20000);
        });
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1514 Black Temple: Supremus

// port 22898 boss_supremus Outland/BlackTemple/boss_supremus.cpp
/// 4.1514 boss_supremus (BossAI, DATA_SUPREMUS). Engaged: the phase loop starting snared-off (the Hateful Strike phase), Berserk
/// with its emote at 15 minutes (the other abilities cancelled), Molten Punch every 15-20 s from 20 s. Each phase (re)starts
/// a minute later from the snare state: the threat reset; the Hateful Strike phase - Hateful Strike at the melee-range unit of
/// his threat list with the most health every 1.5-15 s from 8-15 s, the ground-punch emote when leaving the gaze phase, the
/// snare removed; the gaze phase - the snare on himself, Volcanic Eruption at a random character within 100 yd every 10-18 s
/// from 5 s (the ground-crack emote on a cast), a new fixate every 10 s from 0 s (threat reset, 5 000 000 threat on a random
/// character within 100 yd, its emote, the Charge when within 40 yd). A summoned Supremus Volcano (23085) casts its eruption
/// trigger; a punch stalker lives 30 s (InitStats(30000)). He evades outside x 565-865, y 545-1000.
/// Deviations: Molten Punch (40126: the stalker's summon in front of him, TARGET_DEST_CASTER_FRONT) is refused - he summons the
/// stalker 15 yd in front himself (SpellRadius 18); the volcano's Volcanic Eruption trigger (40117) is refused - the volcano
/// casts its EFFECT_1 trigger, Volcanic Geyser 42055 (the periodic eruption damage), without EFFECT_0's dummy visual (40118);
/// Molten Flame (40980 -> 40253, a ground aura of SPELL_ATTR0_CU_ONLY_ONE_AREA_AURA) is refused - 4.1525 the stalker's port
/// carries its burning trail itself (PortSupremusPunchStalker); the taunt and attack-me immunities (ApplySpellImmune) are not applied.
struct PortSupremus : LocalBossAI {
    enum : uint32_t { kSnareSelf=41922, kHatefulStrike=41926, kVolcanicEruption=40276, kVolcanicGeyser=42055, kBerserk=26662,
                      kCharge=41581, kVolcano=23085, kPunchStalker=23095 };
    enum : uint8_t { kEmoteNewTarget=0, kEmotePunchGround=1, kEmoteGroundCrack=2, kEmoteBerserk=3 };
    enum : uint8_t { kGroupAbilities=1, kGroupMoltenPunch=2, kGroupPhaseChange=3 };
    using LocalBossAI::LocalBossAI;
    bool snared() {return std::any_of(me().npcBuffs.begin(),me().npcBuffs.end(),[](const LocalNpcBuff& b){return b.spellId==kSnareSelf;});}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        schedulePhase(true);
        scheduler.schedule(15u*60000u,[this](LocalTaskContext&){
            doCastSelf(kBerserk,true);talk(kEmoteBerserk);
            scheduler.cancelGroup(kGroupAbilities);scheduler.cancelGroup(kGroupMoltenPunch);scheduler.cancelGroup(kGroupPhaseChange);
        });
        scheduler.scheduleGroup(20000,kGroupMoltenPunch,[this](LocalTaskContext& c){moltenPunch();c.repeat(15000,20000);});
    }
    void moltenPunch() {
        // DoCastSelf(SPELL_MOLTEN_PUNCH) (refused): its summon 15 yd in front - JustSummoned's InitStats(30000)
        const float o=me().orientation;
        summon(kPunchStalker,me().x+std::cos(o)*15.f,me().y+std::sin(o)*15.f,me().z,o,kLocalSummonTimed,30000);
    }
    void schedulePhase(bool isSnared) {
        scheduler.cancelGroup(kGroupAbilities);
        scheduler.scheduleGroup(60000,kGroupPhaseChange,[this](LocalTaskContext&){schedulePhase(snared());});
        resetAllThreat();
        if(isSnared) {
            scheduler.scheduleGroup(8000,15000,kGroupAbilities,[this](LocalTaskContext& c){
                if(const uint64_t t=hatefulStrikeTarget())doCast(t,kHatefulStrike);
                c.repeat(1500,15000);
            });
            if(snared())talk(kEmotePunchGround);
            removeAurasDueToSpell(kSnareSelf);
        } else {
            doCastSelf(kSnareSelf,true);
            scheduler.scheduleGroup(5000,kGroupAbilities,[this](LocalTaskContext& c){
                if(doCastRandomTarget(kVolcanicEruption,0,100.f,true))talk(kEmoteGroundCrack);
                c.repeat(10000,18000);
            }).scheduleGroup(0,kGroupAbilities,[this](LocalTaskContext& c){
                if(const uint64_t t=selectTarget(Select::Random,0,100.f,true)) {
                    resetAllThreat();addThreat(t,5000000);talk(kEmoteNewTarget);
                    if(withinDist(t,40.f))doCast(t,kCharge);
                }
                c.repeat(10000);
            });
        }
    }
    uint64_t hatefulStrikeTarget() {
        uint64_t best=0;uint32_t bestHealth=0;
        for(const auto& e:me().threat) {
            if(!e.guid||!withinMeleeRange(e.guid))continue;
            uint32_t h=0;
            if(auto* p=playerUnit(e.guid)){if(p->dead)continue;h=p->health;}
            else if(auto* m=creatureUnit(e.guid)){if(m->dead)continue;h=m->health;}
            else continue;
            if(!best||h>bestHealth){best=e.guid;bestHealth=h;}
        }
        return best;
    }
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        if(s.entry==kVolcano)castSpellBy(s,s.guid,kVolcanicGeyser,true); // summon->CastSpell(summon, 40117): its geyser trigger
    }
    void updateAI(uint32_t diff) override {
        if(engaged()&&(me().x<565.f||me().x>865.f||me().y<545.f||me().y>1000.f)){enterEvadeModeOf(me());return;} // CheckEvadeIfOutOfCombatArea
        LocalBossAI::updateAI(diff);
    }
};

// port 23095 npc_supremus_punch_invisible_stalker Outland/BlackTemple/boss_supremus.cpp
/// 4.1514 npc_supremus_punch_invisible_stalker: Molten Flame on itself, following a random character of Supremus' threat list
/// within 100 yd, idle after 6-10 s.
/// 4.1525 Molten Flame (40980: PERIODIC_TRIGGER_SPELL, 500 ms, of 40253 - a PERSISTENT_AREA_AURA at the caster, 8 yd,
/// SpellDuration 1 = 10 s, ticking 40265 every 1000 ms: 3325 fire damage) is carried by the port: every 500 ms a flame
/// patch at the stalker's spot that, for 10 s, deals 40265's damage once a second to each living character within 8 yd.
/// Deviations: 40253 stays refused (SPELL_ATTR0_CU_ONLY_ONE_AREA_AURA, DynamicObject), so the patches are the port's own,
/// not dynamic objects (no visual; damage through npcAuraDamage, resisted and absorbed as a creature's fire hit); the
/// ONLY_ONE_AREA_AURA rule itself (one patch's tick per character per second) is kept by ticking each character at
/// most once per second over all patches.
struct PortSupremusPunchStalker : LocalCreatureAI {
    enum : uint32_t { kMoltenFlameDamage=40265, kFlameDamage=3325, kSchoolFire=4 };
    struct Patch { float x,y,z; uint32_t life; };
    std::vector<Patch> patches;
    uint32_t dropMs=500,tickMs=1000;
    using LocalCreatureAI::LocalCreatureAI;
    void isSummonedBy(uint64_t summoner) override {
        if(auto* s=creatureUnit(summoner))if(auto* ai=g.creatureAI(*s))
            if(const uint64_t t=ai->selectTarget(Select::Random,0,100.f,true))moveFollow(t,0.f,0.f);
        scheduler.schedule(6000,10000,[this](LocalTaskContext&){stopMoving();});
    }
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        for(auto& p:patches)p.life=p.life>diff?p.life-diff:0;
        std::erase_if(patches,[](const Patch& p){return p.life==0;});
        if(dropMs<=diff){dropMs=500;patches.push_back({me().x,me().y,me().z,10000});}else dropMs-=diff; // 40980's 500 ms trigger of 40253
        if(tickMs>diff){tickMs-=diff;return;}
        tickMs=1000;
        for(auto* pl:players())if(pl&&!pl->dead&&pl->health&&pl->mapId==me().mapId&&pl->instanceId==me().instanceId)
            for(const auto& p:patches)
                if((pl->x-p.x)*(pl->x-p.x)+(pl->y-p.y)*(pl->y-p.y)<=64.f&&std::fabs(pl->z-p.z)<=8.f) {
                    g.npcAuraDamage(me(),*pl,kMoltenFlameDamage,kSchoolFire,kFlameDamage,players(),true); // 40265 at the character
                    break; // ONLY_ONE_AREA_AURA: one tick per character
                }
    }
};

// ---------------------------------------------------------------- 4.1514 Temple of Ahn'Qiraj: the Prophet Skeram

// port 15263 boss_skeram Kalimdor/TempleOfAhnQiraj/boss_skeram.cpp
/// 4.1514 boss_skeram (BossAI, DATA_SKERAM); the images are summons of his own entry running the same script. Engaged: Arcane
/// Explosion every 8-18 s from 6-12 s, True Fulfillment at the second-nearest character every 20-30 s from 15 s, a blink (one
/// of 4801 / 8195 / 20449) with a threat reset every 10-30 s from 30-45 s, Earth Shock on the tank every 1.2 s from 1.2 s -
/// put back to 1.2 s while he is in melee range of a tank that attacks him; his aggro line (not an image). Below 75 / 50 / 25
/// % (not an image): two images, he turns passive, immune and rooted, his split line, and 2 s later every image and he blink to
/// three different spots, aggressive again, a threat reset, the blink put back to 10-30 s, Initialize Image 400 ms after each
/// image's blink. An image has 10 % (20 % below half, 50 % below a quarter) of his maximum health at his health percentage,
/// casts Birth and stays rooted, passive and immune until its blink. Slay line; an image that evades or dies goes away; his
/// own death his line and DONE.
/// Deviations: Summon Images (747: SUMMON of his entry, two) is refused - he summons the two images at his position himself;
/// PermBindAllPlayers at his death is not carried.
struct PortSkeram : LocalBossAI {
    enum : uint32_t { kArcaneExplosion=26192, kEarthShock=26194, kTrueFulfillment=785, kInitializeImage=3730, kBirth=34115 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSaySplit=2, kSayDeath=3 };
    enum : uint8_t { kGroupArcane=1, kGroupFulfillment=2, kGroupBlink=3, kGroupEarthShock=4 };
    static constexpr uint32_t kBlinkSpells[3]={4801,8195,20449};
    float hpct=75.f;uint8_t flag=0;
    std::vector<uint64_t> copies;
    using LocalBossAI::LocalBossAI;
    bool isImage() {return me().npcSummonType!=0;}
    void setFree(LocalRealmNpc& m,bool free) {
        m.npcReactState=free?2:0;m.npcCombatMove=free;
        g.npcSetUnitFlags(m,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,!free);
    }
    void reset() override {_reset();flag=0;hpct=75.f;setFree(me(),true);}
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void enterEvadeMode() override {
        LocalBossAI::enterEvadeMode();
        if(isImage())despawnOrUnsummon(me());
    }
    void justSummoned(LocalRealmNpc& s) override {
        LocalBossAI::justSummoned(s);
        const float pct=healthBelowPct(25)?0.50f:healthBelowPct(50)?0.20f:0.10f;
        const float myPct=me().maxHealth?float(me().health)/float(me().maxHealth):1.f;
        s.maxHealth=std::max<uint32_t>(1,uint32_t(float(me().maxHealth)*pct));
        s.health=std::max<uint32_t>(1,uint32_t(float(s.maxHealth)*myPct));
        castSpellBy(s,s.guid,kBirth,true);
        setFree(s,false);
        copies.push_back(s.guid);
    }
    void doTeleport(LocalRealmNpc& image) {
        uint8_t r=0;
        if(flag!=0) {
            while(flag&(1u<<r))r=uint8_t(urand(0,2));
            doCastSelf(kBlinkSpells[r]);
            flag|=uint8_t(1u<<r);flag|=uint8_t(1u<<7);
        }
        while(flag&(1u<<r))r=uint8_t(urand(0,2));
        setFree(image,true);
        castSpellBy(image,image.guid,kBlinkSpells[r],true);
        flag|=uint8_t(1u<<r);
        if(flag&(1u<<7))flag=0;
        scheduler.schedule(400,[this](LocalTaskContext&){doCastSelf(kInitializeImage,true);});
    }
    void justDied(uint64_t) override {
        if(!isImage()){_justDied();talk(kSayDeath);}
        else despawnOrUnsummon(me());
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        scheduler.cancelAll();
        scheduler.scheduleGroup(6000,12000,kGroupArcane,[this](LocalTaskContext& c){doCastAOE(kArcaneExplosion);c.repeat(8000,18000);})
                 .scheduleGroup(15000,kGroupFulfillment,[this](LocalTaskContext& c){
                     if(const uint64_t t=selectTarget(Select::MinDistance,1,0.f,true))doCast(t,kTrueFulfillment);
                     c.repeat(20000,30000);})
                 .scheduleGroup(30000,45000,kGroupBlink,[this](LocalTaskContext& c){
                     doCastSelf(kBlinkSpells[urand(0,2)]);resetAllThreat();c.repeat(10000,30000);})
                 .scheduleGroup(1200,kGroupEarthShock,[this](LocalTaskContext& c){doCastVictim(kEarthShock);c.repeat(1200);});
        if(!isImage())talk(kSayAggro);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        if(!isImage()&&hpct>0.f&&healthBelowPct(uint32_t(hpct))) {
            copies.clear();
            for(int i=0;i<2;++i)summon(me().entry,me().x,me().y,me().z,me().orientation,kLocalSummonManual,0); // SPELL_SUMMON_IMAGES
            setFree(me(),false);
            talk(kSaySplit);
            hpct-=25.f;
            scheduler.schedule(2000,[this](LocalTaskContext&){
                setFree(me(),true);
                for(const uint64_t id:copies)if(auto* image=creatureUnit(id);image&&!image->dead&&!image->npcUnsummoned)doTeleport(*image);
                resetAllThreat();
                scheduler.rescheduleGroup(kGroupBlink,urand(10000,30000));
            });
        }
        if(casting())return;
        if(const uint64_t v=victim();v&&withinMeleeRange(v)) {
            doMeleeAttackIfReady();
            if(auto* p=playerUnit(v);p&&p->attackTarget==me().guid)scheduler.rescheduleGroup(kGroupEarthShock,1200);
        }
    }
};
