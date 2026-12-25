// boss ports, AzerothCore 4e80596: Halion with the twilight realm (The Ruby Sanctum), Malygos with the Eye of
// Eternity's encounter creatures, Jarien and Sothos (Stratholme), Solakar Flamewreath and the Rookery Hatcher (Blackrock
// Spire) and Razorgore the Untamed (Blackwing Lair). Timings are normal mode: the heroic-only and 25-player-only branches
// are not run unless named.
//
// Spells the generator refuses are carried by the ports, each named where it is (osony::carriedDamage: the spell's school
// and its Spell.dbc base points and die sides), with no aura, stun, knockback or visual of its own.

// ================================================================ The Ruby Sanctum
//
// The twilight realm is a phase: AzerothCore's Twilight Realm (74807: SPELL_AURA_PHASE 32) puts a character into phase
// 0x20 alone, where Twilight Halion (phaseMask 0x20), the Orb Carrier and its orbs stand; Halion stays in phase 1. Here a
// character that takes a Twilight Portal gets the phase mask 0x20 as a script's SetPhaseMask (smartPhaseOverrides, the
// SET_INGAME_PHASE_MASK path) and loses it at an exit portal; the realm's npcVisibleTo / localPhaseVisible then
// hide each Halion from the other realm's characters (Halion's requiredPhaseMask 1, Twilight Halion's 0x20). The threat
// list holds no character of the other realm (rsh::syncRealm: the local evade would otherwise fire at a victim the creature
// cannot see); a Halion with no character left in its realm holds as not selectable (the local tick keeps the victim of a
// NOT_SELECTABLE creature) where AzerothCore's IsAnyPlayerValid / the empty EnterEvadeMode keep it from evading.
struct rsh { // a struct: these helpers are members of LocalGameplay::Impl
    enum : uint32_t { kMap=724, kHalion=39863, kTwilight=40142, kController=40146, kOrbCarrier=40081, kOrbFocus=40091,
                      kDataIntro1=3, kDataIntro2=4, kDataIntroDone=5, kDataHalion=6,
                      kPortalEnter=202794, kPortalEnterHeroic=202795, kPortalExit=202796, kFlameRing=203007, kTwilightFlameRing=203624,
                      kPhaseMaterial=1, kPhaseTwilight=0x20 };
    static constexpr float kCenterX=3156.037f,kCenterY=533.2656f,kCenterZ=72.9721f;
    /// _corporealityReference (boss_halion.cpp): the material side's aura per corporeality state 0..10.
    static constexpr uint32_t kCorporeality[11]={74836,74835,74834,74833,74832,74826,74827,74828,74829,74830,74831};
    static bool inTwilight(const LocalRealmPlayer& p){return (p.phaseMask&kPhaseTwilight)!=0;}
    /// P14 the portals' SmartAI (smart_scripts 202794 / 202795 / 202796, OnUpdate SET_INGAME_PHASE_MASK 1 / 1 / 32).
    static void portalPhase(LocalTransientObject* o) {
        if(!o)return;
        o->phaseMask=o->entry==kPortalExit?kPhaseTwilight:kPhaseMaterial;
        o->timed=true;o->remainingMs=1001; // the OnUpdate FORCE_DESPAWN at 1000 ms, then the 1 ms despawn delay
    }
    static std::vector<LocalRealmPlayer*> realmPlayers(LocalCreatureAI& ai,bool twilight) {
        auto out=osony::instancePlayers(ai);
        std::erase_if(out,[&](const LocalRealmPlayer* p){return inTwilight(*p)!=twilight;});
        return out;
    }
    static LocalRealmNpc* find(LocalCreatureAI& ai,uint32_t entry) {
        for(auto* m:ai.creaturesWithEntry(entry))if(osony::alive(m))return m;
        return nullptr;
    }
    /// A carried area spell at the characters of one realm within `radius` of a point.
    static void damageRealm(LocalCreatureAI& ai,float x,float y,float z,float radius,bool twilight,uint32_t spell,uint32_t school,uint32_t amount) {
        for(auto* p:realmPlayers(ai,twilight))if(distance2(p->x,p->y,p->z,x,y,z)<=radius*radius)osony::carriedDamage(ai,*p,spell,school,amount,amount);
    }
    /// The threat list of a Halion keeps the characters of its own realm only (each at least on it, SetInCombatWithZone);
    /// a victim in the other realm gives way to the highest threat of its own; none there: the creature holds as not
    /// selectable (see the section's head) until a character arrives.
    static void syncRealm(LocalCreatureAI& ai,bool twilight,bool selectableWhenPresent) {
        auto& m=ai.me();
        if(m.dead)return;
        for(auto& e:m.threat)if(e.guid)if(auto* p=ai.playerUnit(e.guid);p&&inTwilight(*p)!=twilight)e={};
        const auto here=realmPlayers(ai,twilight);
        for(auto* p:here)if(std::none_of(m.threat.begin(),m.threat.end(),[&](const auto& e){return e.guid==p->guid;}))ai.addThreat(p->guid,1);
        if(auto* v=ai.playerUnit(m.targetGuid);!v||inTwilight(*v)!=twilight) {
            uint64_t best=0,amount=0;
            for(const auto& e:m.threat)if(e.guid&&ai.playerUnit(e.guid)&&(!best||e.amount>amount)){best=e.guid;amount=e.amount;}
            if(best)m.targetGuid=best;
        }
        if(selectableWhenPresent)ai.setUnitFlag(kLocalUnitFlagNotSelectable,here.empty());
    }
};

// A carried periodic debuff of Halion's (Fiery Combustion 74562) or Twilight Halion's (Soul Consumption 74792): 4000 every
// 2 s for 30 s, each tick a Mark stack; its expiry (Mark of Combustion / Consumption removed by expire) explodes for
// (1500 + 1250 x stacks) within 12 yd (Fiery Combustion 74607 / Soul Consumption 74799, spell_halion_damage_aoe_summon)
// and leaves a Combustion / Consumption (40001 / 40135) whose aura (74629 / 74803) burns 2625 within 6 yd every second.
// Deviations: the patch is a spot of the port's for 60 s (74610's duration) with a fixed 6 yd (Scale Aura 70507 not
// applied); the explosion's knockback (98 / 124) is not applied; leaving the realm (entering the twilight realm, or a
// Twilight Portal out) ends the debuff without the explosion (spell_halion_twilight_realm_aura / _leave_twilight_realm_aura).
struct HalionMarks {
    struct Debuff { uint64_t player=0; uint32_t remainingMs=30000,tickMs=2000; uint8_t stacks=0; };
    struct Patch { float x=0,y=0,z=0; uint32_t remainingMs=60000,tickMs=1000; };
    std::vector<Debuff> debuffs; std::vector<Patch> patches;
    uint32_t tickSpell=0,explosionSpell=0,patchSpell=0,school=0; bool twilight=false;
    void clear(){debuffs.clear();patches.clear();}
    void apply(uint64_t player){std::erase_if(debuffs,[&](const Debuff& d){return d.player==player;});debuffs.push_back({player});}
    void update(LocalCreatureAI& ai,uint32_t diff) {
        for(auto& d:debuffs) {
            auto* p=ai.playerUnit(d.player);
            if(!p||p->dead||!p->health||p->mapId!=rsh::kMap||rsh::inTwilight(*p)!=twilight){d.remainingMs=0;d.player=0;continue;}
            if(d.tickMs<=diff){d.tickMs+=2000;osony::carriedDamage(ai,*p,tickSpell,school,4000,4000);++d.stacks;}
            d.tickMs-=std::min(d.tickMs,diff);
            if(d.remainingMs<=diff) {
                d.remainingMs=0;
                // spell_halion_damage_aoe_summon: (1500 + 1250 x stacks) x (IsHeroic ? 1.25 : 1) x (Is25ManRaid ? 1.5 : 1).
                const float scale=(ai.isHeroic()?1.25f:1.f)*(ai.is25ManRaid()?1.5f:1.f);
                rsh::damageRealm(ai,p->x,p->y,p->z,12.f,twilight,explosionSpell,school,uint32_t(float(1500u+1250u*d.stacks)*scale));
                patches.push_back({p->x,p->y,p->z});
            } else d.remainingMs-=diff;
        }
        std::erase_if(debuffs,[](const Debuff& d){return !d.remainingMs;});
        for(auto& s:patches) {
            if(s.tickMs<=diff) {
                s.tickMs+=1000;rsh::damageRealm(ai,s.x,s.y,s.z,6.f,twilight,patchSpell,school,2625);
                // heroic: the patch is in both realms (SetPhaseMask(0x01 | 0x20)), so it burns the other realm too.
                if(ai.isHeroic())rsh::damageRealm(ai,s.x,s.y,s.z,6.f,!twilight,patchSpell,school,2625);
            }
            s.tickMs-=std::min(s.tickMs,diff);
            s.remainingMs=s.remainingMs>diff?s.remainingMs-diff:0;
        }
        std::erase_if(patches,[](const Patch& s){return !s.remainingMs;});
    }
};

// port 39863 boss_halion Northrend/ChamberOfAspects/RubySanctum/boss_halion.cpp
// Halion. Reset: Clear Debuffs, invisible and passive; 30 s later visible and aggressive once DATA_HALION_INTRO_DONE
// is DONE (the controller's intro shows him at once). Out of 52 yd of his home no character keeps him (CanAIAttack).
// JustEngagedWith: his aggro line, Cleave at 8-10 s (8-10 s), Tail Lash at 10 s (10 s), Flame Breath at 10-15 s (10-12 s),
// the flame rings closed at 5 s, Meteor Strike at 20-25 s (40 s) with its line, Fiery Combustion at a random character of his
// realm at 15-18 s (25 s), the health check every second, Berserk (26662, both Halions) at 8 min. Below 75 %: his phase two
// line, Twilight Phasing - Twilight Halion at his home with the Twilight Portal at his spot - and his events wait (he stays
// not selectable and passive while transformed). Twilight Division (Twilight Halion at 50 %) brings him back. His damage
// taken goes to the controller's corporeality count from phase two on (DamageTaken); his health is shared with Twilight
// Halion (Copy Damage 74810). His death: his line, Twilight Halion and the controller die.
// Deviations:
//  * Meteor Strike targeting 74638 (spell_halion_meteor_strike_targeting / _marker_aura / _spread_aura, refused) is carried:
//    a random character of his realm marks its spot, 6.5 s later Meteor Strike 74648 (18750 fire within 12 yd) there, then
//    the four flames spreading outward from it (north, east, south, west: a new Meteor Strike flame every 1.5 s 5 yd
//    further, eight each) - each spot burns Meteor Strike 74717 (4713 fire within 3 yd) every second for 30 s. 4.1899 in the
//    25-player heroic each spreading flame (NPC_METEOR_STRIKE_FLAME) brings a hidden Living Ember 40683 with 90 % chance
//    while fewer than the embers alive at the strike plus 12 are summoned (JustSummoned); its SmartAI shows it 2 s later.
//  * Twilight Phasing 74808 (spell_halion_twilight_phasing, refused): the transform is not shown - he is hidden
//    (SetVisible) and not selectable instead; the portal 202794 is summoned directly (Summon Twilight Portal 74809's object).
//  * Fiery Combustion 74562 (refused) is carried (HalionMarks); Clear Debuffs 75396 (refused) is not cast.
//  * Copy Damage 74810 (refused): each Halion's damage taken is taken off the other's health, both kept at the lower one.
//  * The corporeality world states have no counterpart. P20 LAN272 the encounter frames (SendEncounterUnit): Halion ENGAGE 1
//    at JustEngagedWith, DISENGAGE at his evade and death; Twilight Halion ENGAGE 2 2 s into his fight, DISENGAGE at his
//    death; REFRESH_FRAMES to a character entering or leaving the twilight realm (at once, not 500 ms after Twilight Realm's
//    apply / remove).
struct PortHalion : LocalBossAI {
    enum : uint32_t { kCleave=74524,kTailLash=74531,kFlameBreath=74525,kBerserk=26662,kFieryCombustionCarried=74562,
                      kCombustionExplosionCarried=74607,kCombustionPatchCarried=74630,kMeteorStrike=74648,kMeteorFlameCarried=74717 };
    enum : uint8_t { kSayRegenerate=0,kSayIntro=1,kSayAggro=2,kSayMeteor=3,kSayPhaseTwo=4,kSayDeath=5,kSayKill=6,kSayBerserk=7,
                     kEmotePot=8,kEmotePip=9 };
    enum : uint8_t { kGroupFight=1 };
    struct Flame { float x,y,z,dx,dy; uint8_t steps=0; uint32_t spreadMs=1500,remainingMs=30000,tickMs=1000; };
    bool phased=false,phaseThree=false,healthChecked=false;
    uint32_t visibilityMs=0,meteorMs=0,livingEmberCount=0; float meteorX=0,meteorY=0,meteorZ=0;
    static constexpr uint32_t kLivingEmber=40683;
    /// Halion's JustSummoned: summons.Summon alone for the ember (its SmartAI joins the fight 4 s later).
    void justSummoned(LocalRealmNpc& s) override {if(s.entry==kLivingEmber){summons.push_back(s.guid);return;}LocalBossAI::justSummoned(s);}
    uint32_t livingEmbers() {
        uint32_t n=0;
        for(const auto id:summons)if(auto* c=g.npc(id);c&&!c->dead&&c->entry==kLivingEmber)++n;
        return n;
    }
    std::vector<Flame> flames; HalionMarks combustion; std::vector<uint64_t> portals;
    PortHalion(Impl& owner,const LocalRealmNpc& n):LocalBossAI(owner,n) {
        combustion.tickSpell=kFieryCombustionCarried;combustion.explosionSpell=kCombustionExplosionCarried;
        combustion.patchSpell=kCombustionPatchCarried;combustion.school=4;combustion.twilight=false;
    }
    void reset() override {
        LocalBossAI::reset();
        if(engaged()||me().dead)return;
        me().requiredPhaseMask=rsh::kPhaseMaterial;
        phased=phaseThree=false;flames.clear();combustion.clear();meteorMs=0;
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
        setVisible(false);setReactState(0);visibilityMs=30000;
        despawnPortals();
        if(me().instanceId)g.instanceHandleGameObject(rsh::kMap,me().instanceId,rsh::kFlameRing,true);
    }
    void despawnPortals(){const auto list=portals;portals.clear();g.despawnObjects([&](const LocalTransientObject& o){return std::find(list.begin(),list.end(),o.guid)!=list.end();},players());}
    /// The controller's EVENT_INTRO_PROGRESS_4.
    void showAfterIntro(){setVisible(true);setReactState(2);talk(kSayIntro);}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayAggro);
        sendEncounterUnit(kEncounterFrameEngage,me(),1); // P20 LAN272
        startFight();
        scheduler.schedule(5000,[this](LocalTaskContext&){
            g.instanceHandleGameObject(rsh::kMap,me().instanceId,rsh::kFlameRing,false);
            g.instanceHandleGameObject(rsh::kMap,me().instanceId,rsh::kTwilightFlameRing,false);
        });
        scheduler.schedule(480000,[this](LocalTaskContext&){
            doCastSelf(kBerserk,true);talk(kSayBerserk);
            if(auto* t=rsh::find(*this,rsh::kTwilight))castSpellBy(*t,t->guid,kBerserk,true);
        });
        healthChecked=false;
        scheduler.schedule(1000,[this](LocalTaskContext& c){
            if(healthBelowPct(75)){healthChecked=true;twilightPhasing();return;}
            c.repeat();
        });
    }
    void startFight() {
        scheduler.scheduleGroup(8000,10000,kGroupFight,[this](LocalTaskContext& c){doCastVictim(kCleave);c.repeat(8000,10000);});
        scheduler.scheduleGroup(10000,kGroupFight,[this](LocalTaskContext& c){doCastSelf(kTailLash);c.repeat(10000);});
        scheduler.scheduleGroup(10000,15000,kGroupFight,[this](LocalTaskContext& c){doCastVictim(kFlameBreath);c.repeat(10000,12000);});
        scheduler.scheduleGroup(20000,25000,kGroupFight,[this](LocalTaskContext& c){meteorStrike();c.repeat(40000);});
        scheduler.scheduleGroup(15000,18000,kGroupFight,[this](LocalTaskContext& c){
            const auto here=rsh::realmPlayers(*this,false);
            if(!here.empty())combustion.apply(here[urand(0,uint32_t(here.size()-1))]->guid);
            c.repeat(25000);
        });
    }
    void meteorStrike() {
        const auto here=rsh::realmPlayers(*this,false);
        if(here.empty())return;
        const auto* t=here[urand(0,uint32_t(here.size()-1))];
        meteorX=t->x;meteorY=t->y;meteorZ=t->z;meteorMs=6500;
        livingEmberCount=livingEmbers(); // 4.1899 EVENT_METEOR_STRIKE: _livingEmberCount
        talk(kSayMeteor);
    }
    void twilightPhasing() {
        talk(kSayPhaseTwo);
        phased=true;
        scheduler.cancelGroup(kGroupFight);
        setUnitFlag(kLocalUnitFlagNotSelectable,true);setReactState(0);setVisible(false);
        interruptNonMeleeSpells();
        if(auto* o=g.summonObject(me(),rsh::kPortalEnter,me().x,me().y,me().z,me().orientation,0,false,0,0,players())){rsh::portalPhase(o);portals.push_back(o->guid);}
        if(auto* t=summon(rsh::kTwilight,me().homeX,me().homeY,me().homeZ,me().orientation,kLocalSummonManual,0))t->health=me().health;
    }
    /// spell_halion_twilight_division: the transform ends (he is selectable and aggressive again) and his events resume.
    void twilightDivision() {
        if(!phased||phaseThree)return;
        phaseThree=true;
        setUnitFlag(kLocalUnitFlagNotSelectable,false);setReactState(2);setVisible(true);
        startFight();
    }
    void addPortal(uint64_t guid){portals.push_back(guid);}
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSayKill,victim);}
    void justDied(uint64_t killer) override {
        LocalBossAI::justDied(killer);
        talk(kSayDeath);
        sendEncounterUnit(kEncounterFrameDisengage,me()); // P20 LAN272
        combustion.clear();flames.clear();despawnPortals();
        if(auto* t=rsh::find(*this,rsh::kTwilight))g.npcKillSelf(*t,players());
        if(auto* c=rsh::find(*this,rsh::kController))g.npcKillSelf(*c,players());
        g.instanceHandleGameObject(rsh::kMap,me().instanceId,rsh::kFlameRing,true);
    }
    void enterEvadeMode() override {
        sendEncounterUnit(kEncounterFrameDisengage,me()); // P20 LAN272
        if(auto* c=rsh::find(*this,rsh::kController))doActionOf(*c,3); // ACTION_RESET_ENCOUNTER
        LocalBossAI::enterEvadeMode();
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(!damage)return;
        if(healthChecked)if(auto* c=rsh::find(*this,rsh::kController))setDataOn(*c,2,damage); // DATA_MATERIAL_DAMAGE_TAKEN
        if(auto* t=rsh::find(*this,rsh::kTwilight))t->health=uint32_t(std::min<uint64_t>(t->health,me().health>damage?me().health-damage:1));
    }
    void updateAI(uint32_t diff) override {
        if(visibilityMs) {
            if(visibilityMs<=diff) {
                visibilityMs=0;
                const bool done=bossState(rsh::kDataIntroDone)==kLocalBossDone;
                setVisible(done);setReactState(done?2:0);
            } else visibilityMs-=diff;
        }
        combustion.update(*this,diff);
        updateMeteor(diff);
        if(engaged())rsh::syncRealm(*this,false,phaseThree||!phased);
        if(phased&&!phaseThree){scheduler.update(diff);return;} // EVENT_TRIGGER_BERSERK runs on _events2
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
    void updateMeteor(uint32_t diff) {
        if(meteorMs) {
            if(meteorMs<=diff) {
                meteorMs=0;
                rsh::damageRealm(*this,meteorX,meteorY,meteorZ,12.f,false,kMeteorStrike,4,18750);
                flames.push_back({meteorX,meteorY,meteorZ,0.f,0.f,8});
                for(const auto& d:{std::pair{0.f,1.f},std::pair{1.f,0.f},std::pair{0.f,-1.f},std::pair{-1.f,0.f}})
                    flames.push_back({meteorX,meteorY,meteorZ,d.first,d.second,0});
            } else meteorMs-=diff;
        }
        const size_t count=flames.size();
        for(size_t i=0;i<count;++i) {
            auto f=flames[i];
            if(f.tickMs<=diff){f.tickMs+=1000;rsh::damageRealm(*this,f.x,f.y,f.z,3.f,false,kMeteorFlameCarried,4,4713);}
            f.tickMs-=std::min(f.tickMs,diff);
            if(f.steps<8&&(f.dx!=0.f||f.dy!=0.f)) {
                if(f.spreadMs<=diff) {
                    f.spreadMs=0;
                    Flame next=f;next.x+=f.dx*5.f;next.y+=f.dy*5.f;next.steps=uint8_t(f.steps+1);next.spreadMs=1500;next.remainingMs=30000;next.tickMs=1000;
                    flames.push_back(next);f.steps=8;
                    // JustSummoned(NPC_METEOR_STRIKE_FLAME): Is25ManRaid() && IsHeroic() && roll_chance_i(90)
                    if(is25ManRaid()&&isHeroic()&&urand(0,99)<90&&livingEmbers()<livingEmberCount+12)
                        if(auto* e=summon(kLivingEmber,next.x,next.y,next.z,0.f,kLocalSummonCorpseTimed,1000))e->npcHidden=true;
                } else f.spreadMs-=diff;
            }
            f.remainingMs=f.remainingMs>diff?f.remainingMs-diff:0;
            flames[i]=f;
        }
        std::erase_if(flames,[](const Flame& f){return !f.remainingMs;});
    }
};

// port 40142 boss_twilight_halion Northrend/ChamberOfAspects/RubySanctum/boss_halion.cpp
// port 40142 boss_twilight_halion Northrend/ChamberOfAspects/RubySanctum/boss_twilight_halion.cpp
// Twilight Halion (summoned by Twilight Phasing at Halion's home, in phase 0x20): Halion's health, Dusk Shroud
// (75476), in combat with his realm's characters, defensive. Cleave at 8-10 s (8-10 s), Tail Lash at 10 s (10 s), Dark Breath
// at 10-15 s (10-12 s), Soul Consumption at a random character of the twilight realm at 20 s (20 s), the Shadow Pulsars at
// 16 s (29 s; his sphere line and the laser warning, the Orb Carrier shooting 5 s later), the health check every second:
// below 50 % Twilight Division with his phase three line. His death kills Halion (the killer's) and the controller.
// Deviations: Copy Damage 74810 is shared health (see Halion); Soul Consumption 74792 is carried (HalionMarks, the twilight
// realm's); Twilight Division 75063 (spell_halion_twilight_division, refused) is carried as its script: the controller's
// exit portals and corporeality start, Halion's transform ends. His empty EnterEvadeMode is the realm hold (rsh::syncRealm).
struct PortTwilightHalion : LocalCreatureAI {
    enum : uint32_t { kCleave=74524,kTailLash=74531,kDarkBreath=74806,kDuskShroud=75476,kSoulConsumptionCarried=74792,
                      kConsumptionExplosionCarried=74799,kConsumptionPatchCarried=74802 };
    enum : uint8_t { kSaySpherePulse=1,kSayPhaseThree=2,kEmoteTit=3,kEmoteTot=4,kEmoteWarnLaser=5,kSayKill=6 };
    bool started=false,divided=false;
    HalionMarks consumption;
    PortTwilightHalion(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n) {
        scheduler.setValidator([this]{return !casting();});
        consumption.tickSpell=kSoulConsumptionCarried;consumption.explosionSpell=kConsumptionExplosionCarried;
        consumption.patchSpell=kConsumptionPatchCarried;consumption.school=32;consumption.twilight=true;
    }
    void reset() override {
        me().requiredPhaseMask=rsh::kPhaseTwilight;
        if(auto* h=rsh::find(*this,rsh::kHalion))me().health=std::min(me().maxHealth,h->health);
        addAura(kDuskShroud,guid);
        setReactState(1);
        setInCombatWithZone();
    }
    void enterEvadeMode() override {}
    void start() {
        started=true;
        scheduler.schedule(2000,[this](LocalTaskContext&){sendEncounterUnit(kEncounterFrameEngage,me(),2);}); // P20 LAN272 EVENT_SEND_ENCOUNTER_UNIT
        scheduler.schedule(8000,10000,[this](LocalTaskContext& c){doCastVictim(kCleave);c.repeat(8000,10000);});
        scheduler.schedule(10000,[this](LocalTaskContext& c){doCastSelf(kTailLash);c.repeat(10000);});
        scheduler.schedule(10000,15000,[this](LocalTaskContext& c){doCastVictim(kDarkBreath);c.repeat(10000,12000);});
        scheduler.schedule(20000,[this](LocalTaskContext& c){
            const auto here=rsh::realmPlayers(*this,true);
            if(!here.empty())consumption.apply(here[urand(0,uint32_t(here.size()-1))]->guid);
            c.repeat(20000);
        });
        scheduler.schedule(16000,[this](LocalTaskContext& c){
            talk(kSaySpherePulse);talk(kEmoteWarnLaser);
            scheduler.schedule(5000,[this](LocalTaskContext&){if(auto* o=rsh::find(*this,rsh::kOrbCarrier))doActionOf(*o,1);}); // ACTION_SHOOT
            c.repeat(29000);
        });
        scheduler.schedule(1000,[this](LocalTaskContext& c){
            if(healthBelowPct(50)){division();return;}
            c.repeat();
        });
    }
    void division() {
        if(divided)return;
        divided=true;
        interruptNonMeleeSpells();talk(kSayPhaseThree);
        if(auto* c=rsh::find(*this,rsh::kController))doActionOf(*c,4); // the exit portals, ACTION_CHECK_CORPOREALITY
        if(auto* h=rsh::find(*this,rsh::kHalion))if(auto* ai=dynamic_cast<PortHalion*>(g.bindAI(*h,players())))ai->twilightDivision();
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSayKill,victim);}
    void justDied(uint64_t killer) override {
        consumption.clear();
        // P20 LAN272 the reference sends it after the two kills; first here, while this creature's record is surely in place
        // (the kills run the others' hooks) - the frames are cleared by guid, so the order changes nothing.
        sendEncounterUnit(kEncounterFrameDisengage,me());
        if(auto* h=rsh::find(*this,rsh::kHalion))g.npcKillSelf(*h,players());
        if(auto* c=rsh::find(*this,rsh::kController))g.npcKillSelf(*c,players());
        (void)killer;
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(!damage)return;
        if(auto* c=rsh::find(*this,rsh::kController))setDataOn(*c,1,damage); // DATA_TWILIGHT_DAMAGE_TAKEN
        if(auto* h=rsh::find(*this,rsh::kHalion))h->health=uint32_t(std::min<uint64_t>(h->health,me().health>damage?me().health-damage:1));
    }
    void updateAI(uint32_t diff) override {
        consumption.update(*this,diff);
        rsh::syncRealm(*this,true,true);
        if(auto* h=rsh::find(*this,rsh::kHalion)){const uint32_t low=std::min(h->health,me().health);if(low){h->health=low;me().health=low;}}
        if(!updateVictim())return;
        if(!started)start();
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// port 40146 npc_halion_controller Northrend/ChamberOfAspects/RubySanctum/boss_halion.cpp
// the Halion Controller (NullCreatureAI). ACTION_INTRO_HALION: 2 s later Cosmetic Fire Pillar (76006), 5 s later
// DATA_HALION_INTRO1 DONE, 5 s later DATA_HALION_INTRO2 DONE, 4 s later DATA_HALION_INTRO_DONE DONE with Fiery Explosion and
// 0.5 s later Halion visible and aggressive with his intro line. Twilight Division: the exit portals and the corporeality
// check 7 s later, then every 10 s: with the instance in progress, the material / twilight damage ratio since the last check
// (each side counted from 1) below 0.98 raises the corporeality (0..10, from 5), above 1.02 lowers it; a side that took no
// damage brings Twilight Mending 4 s later. A change swaps each Halion's corporeality aura (Halion's _corporealityReference[c],
// Twilight Halion's [10 - c]) with their emotes. ACTION_RESET_ENCOUNTER: the check stops, the counts and state reset.
// P14 the exit portals: Summon Exit Portals (74804: two Twilight Portals 202795; 74805: two exit portals 202796; serverside
// SUMMON_OBJECT_WILD at the controller) with spell_halion_summon_exit_portals' offsets - 74804's 35 yd along x, 74805's 35 yd
// along y, one each way - each in its own SmartAI row's phase (rsh::portalPhase).
// Deviations: Fiery Explosion 76010 (unsupported effects) is not cast; the portals are their objects summoned directly (the
// spells are serverside and refused); Twilight Mending 75509 (refused) is carried as its
// HEAL_PCT 2 % on both Halions; the 50 % state's aura (74826: 0 % / 0 %) is not cast (no effect either way); the corporeality
// world states have no counterpart.
struct PortHalionController : LocalCreatureAI {
    enum : uint32_t { kFirePillar=76006 };
    enum : int32_t { kActionIntro=-4014601,kActionCheckCorporeality=2,kActionReset=3,kActionDivision=4 };
    uint8_t corporeality=5; uint64_t materialDamage=1,twilightDamage=1; bool checking=false;
    PortHalionController(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n){}
    void reset() override {scheduler.cancelAll();checking=false;}
    void setData(uint32_t id,uint32_t value) override {
        if(!checking)return;
        if(id==2)materialDamage+=value;else twilightDamage+=value;
    }
    void doAction(int32_t action) override {
        if(action==kActionIntro) {
            scheduler.schedule(2000,[this](LocalTaskContext&){
                doCastSelf(kFirePillar);
                scheduler.schedule(5000,[this](LocalTaskContext&){
                    setBossState(rsh::kDataIntro1,kLocalBossDone);
                    scheduler.schedule(5000,[this](LocalTaskContext&){
                        setBossState(rsh::kDataIntro2,kLocalBossDone);
                        scheduler.schedule(4000,[this](LocalTaskContext&){
                            setBossState(rsh::kDataIntroDone,kLocalBossDone);
                            scheduler.schedule(500,[this](LocalTaskContext&){
                                if(auto* h=rsh::find(*this,rsh::kHalion))if(auto* ai=dynamic_cast<PortHalion*>(g.bindAI(*h,players())))ai->showAfterIntro();
                            });
                        });
                    });
                });
            });
        } else if(action==kActionDivision) {
            const auto place=[&](uint32_t object,float dx,float dy){
                if(auto* o=g.summonObject(me(),object,me().x+dx,me().y+dy,me().z,0.f,0,false,0,0,players()))
                    if(rsh::portalPhase(o);auto* h=rsh::find(*this,rsh::kHalion))if(auto* ai=dynamic_cast<PortHalion*>(g.bindAI(*h,players())))ai->addPortal(o->guid);};
            for(const float d:{-35.f,35.f})place(rsh::kPortalEnterHeroic,d,0.f); // 74804 (EFFECT_1 -35, EFFECT_0 +35 on x)
            for(const float d:{-35.f,35.f})place(rsh::kPortalExit,0.f,d);        // 74805 (on y)
            doAction(kActionCheckCorporeality);
        } else if(action==kActionCheckCorporeality) {
            materialDamage=twilightDamage=1;corporeality=5;checking=true;
            scheduler.schedule(7000,[this](LocalTaskContext& c){if(!checking)return;updateCorporeality();c.repeat(10000);});
        } else if(action==kActionReset) {
            scheduler.cancelAll();checking=false;materialDamage=twilightDamage=1;corporeality=5;
        }
    }
    void updateCorporeality() {
        if(bossState(rsh::kDataHalion)!=kLocalBossInProgress){doAction(kActionReset);return;}
        const uint8_t old=corporeality;
        const float ratio=float(materialDamage)/float(twilightDamage);
        if(twilightDamage==1||materialDamage==1)scheduler.schedule(4000,[this](LocalTaskContext&){
            for(const uint32_t e:{uint32_t(rsh::kHalion),uint32_t(rsh::kTwilight)})if(auto* m=rsh::find(*this,e)) // Twilight Mending 75509
                m->health=uint32_t(std::min<uint64_t>(m->maxHealth,uint64_t(m->health)+uint64_t(m->maxHealth)*2/100));
        });
        materialDamage=twilightDamage=1;
        if(ratio<0.98f){if(corporeality==10)return;++corporeality;}
        else if(ratio>1.02f){if(corporeality==0)return;--corporeality;}
        else return;
        if(auto* t=rsh::find(*this,rsh::kTwilight)) {
            g.npcEraseBuffs(*t,[&](const LocalNpcBuff& b){return b.spellId==rsh::kCorporeality[10-old];});
            if(corporeality!=5)castSpellBy(*t,t->guid,rsh::kCorporeality[10-corporeality],true);
            talkBy(*t,old<corporeality?PortTwilightHalion::kEmoteTot:PortTwilightHalion::kEmoteTit);
        }
        if(auto* h=rsh::find(*this,rsh::kHalion)) {
            g.npcEraseBuffs(*h,[&](const LocalNpcBuff& b){return b.spellId==rsh::kCorporeality[old];});
            if(corporeality!=5)castSpellBy(*h,h->guid,rsh::kCorporeality[corporeality],true);
            talkBy(*h,old>corporeality?PortHalion::kEmotePot:PortHalion::kEmotePip);
        }
    }
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
};

// port 40081 npc_orb_carrier Northrend/ChamberOfAspects/RubySanctum/boss_halion.cpp
// the Orb Carrier (in phase 0x20; Vehicle 718: the Shadow Orbs 40083 / 40100 in its seats 46 yd to its left and
// right). It faces the Orb Rotation Focus (Track Rotation 74758 at 40091, which walks its circle path 426390). ACTION_SHOOT:
// Twilight Pulse Periodic on both orbs and the Twilight Cutter between them (the heroic east / west pair: Vehicle 718 has
// no third and fourth seat, so it never fires).
// Deviations: Twilight Cutter 74768 (spell_halion_twilight_cutter, refused) is carried: for its 9 s, every 0.3 s Twilight
// Cutter 74769 hits each character of the twilight realm within 2.5 yd of the segment between the orbs (13875 shadow;
// TwilightCutterSelector's IsInBetween); the orbs' place is computed from the carrier's facing (the seats' 46 yd); Twilight
// Pulse Periodic 78861 is cast at the carrier itself (the orbs are not separate creatures of the port).
struct PortOrbCarrier : LocalCreatureAI {
    enum : uint32_t { kTrackRotation=74758,kPulse=78861,kCutterCarried=74769 };
    uint32_t cutterMs=0,cutterTickMs=0;
    PortOrbCarrier(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n){}
    void reset() override {setReactState(0);me().requiredPhaseMask=rsh::kPhaseTwilight;cutterMs=0;}
    void doAction(int32_t action) override {
        if(action!=1)return;
        doCastSelf(kPulse,true);
        cutterMs=9000;cutterTickMs=300;
    }
    void updateAI(uint32_t diff) override {
        if(auto* f=findNearestCreature(rsh::kOrbFocus,120.f))setFacing(std::atan2(f->y-me().y,f->x-me().x));
        if(!cutterMs)return;
        if(cutterTickMs<=diff) {
            cutterTickMs+=300;
            const float o=me().orientation+float(M_PI)/2.f;
            const float ax=me().x+46.f*std::cos(o),ay=me().y+46.f*std::sin(o),bx=me().x-46.f*std::cos(o),by=me().y-46.f*std::sin(o);
            for(auto* p:rsh::realmPlayers(*this,true))
                if(osony::segmentDistance2d(p->x,p->y,ax,ay,bx,by)<=2.5f)osony::carriedDamage(*this,*p,kCutterCarried,32,13875,13875);
        }
        cutterTickMs-=std::min(cutterTickMs,diff);
        cutterMs=cutterMs>diff?cutterMs-diff:0;
    }
};

/// 4.1662 a Twilight Portal (202794 / 202795: Twilight Realm 74807 at the user) or an exit portal (202796: Leave Twilight
/// Realm 74812) of Halion's encounter: the character's phase mask becomes 0x20 / returns (see the section's head); both
/// Halions' threat lists follow at once (rsh::syncRealm). Entering removes the carried Fiery Combustion, leaving the
/// carried Soul Consumption, without their explosions. P14 each portal's phase is its own SmartAI row's (OnUpdate SET_INGAME_
/// PHASE_MASK, over the summoner's mask the object first takes): the Twilight Portals (202794 / 202795) phase 1 - seen and used
/// from the material realm alone -, the exit portals (202796) phase 0x20 - from the twilight realm alone (rsh::portalPhase).
/// P14 and the rows' OnUpdate FORCE_DESPAWN (first timer 1000 ms; delay 0, raised to 1 ms): settled from the source -
/// SmartScript::UpdateTimer runs UPDATE (60) for an object script with no phase or flag gate (event_phase_mask 0,
/// event_flags 0), SMART_ACTION_FORCE_DESPAWN calls GameObject::DespawnOrUnsummon(1ms), and GO_JUST_DEACTIVATED deletes a
/// goober a spell summoned with no respawn time (74809's duration is -1, 74804 / 74805 have none: SetRespawnTime(0)) -
/// GetSpellId() set, so Delete(). Each portal therefore leaves about 1 s after it appears, as in AzerothCore at the pin.
bool halionPortalUsed(LocalRealmPlayer& p,LocalTransientObject& o,const std::vector<LocalRealmPlayer*>& players,std::string& result) {
    const bool enter=o.entry!=rsh::kPortalExit;
    result="Twilight Portal";
    if(enter==rsh::inTwilight(p))return true;
    if(enter){smartPhaseOverrides[p.guid]=rsh::kPhaseTwilight;p.phaseMask=rsh::kPhaseTwilight;}
    else{smartPhaseOverrides.erase(p.guid);p.phaseMask=rsh::kPhaseMaterial;}
    for(auto& m:npcs) {
        if(m.mapId!=o.mapId||m.instanceId!=o.instanceId||m.dead||m.npcUnsummoned||m.npcDespawned)continue;
        if(m.entry==rsh::kHalion)if(auto* ai=dynamic_cast<PortHalion*>(bindAI(m,players))) {
            std::erase_if(ai->combustion.debuffs,[&](const HalionMarks::Debuff& d){return d.player==p.guid;});
            rsh::syncRealm(*ai,false,ai->phaseThree||!ai->phased);
        }
        if(m.entry==rsh::kTwilight)if(auto* ai=dynamic_cast<PortTwilightHalion*>(bindAI(m,players))) {
            std::erase_if(ai->consumption.debuffs,[&](const HalionMarks::Debuff& d){return d.player==p.guid;});
            rsh::syncRealm(*ai,true,true);
        }
    }
    // P20 LAN272 Twilight Realm's apply / remove (spell_halion_twilight_realm / spell_halion_leave_twilight_realm): the
    // SendEncounterUnit event's ENCOUNTER_FRAME_REFRESH_FRAMES to this character while Halion is IN_PROGRESS - at once here,
    // not 500 ms later. Not kept: the event's removal of Twilight Realm when Halion is not IN_PROGRESS by then.
    if(bossState(o.instanceId,rsh::kDataHalion)==kLocalBossInProgress)addressedNotice(kLocalNoticeEncounterUnit,p,0,0,7);
    LOG_INFO("[LOCAL_BOSS] Halion portal player=",p.guid," twilight=",enter?1:0);
    return true;
}

// ================================================================ The Eye of Eternity
//
// Platform and realm notes: the realm has no destructible-platform collision and no zone light overrides, so the platform's
// destruction (Destroy Platform 59084 / 59099 at the World Trigger, event 20158) is its spells alone - the characters stay
// on the platform and ride their Wyrmrest Skytalons from where they stand; the Focusing Iris and the exit portal are not
// phased out (DATA_HIDE_IRIS_AND_PORTAL) and the iris' activation (DATA_SET_IRIS_INACTIVE: 61012 at a trigger) is not shown.
// A creature this file makes NON_ATTACKABLE while it keeps fighting is NOT_SELECTABLE instead (the local evade ends the
// fight of a creature its victim cannot attack, but keeps the victim of a NOT_SELECTABLE one).
struct eoe {
    enum : uint32_t { kMap=616, kMalygos=28859, kPortal=30118, kTrigger=22517, kPowerSpark=30084, kVortex=30090, kNexusLord=30245,
                      kScion=30249, kHoverDisk=30248, kArcaneOverload=30282, kSurgeOfPower=30334, kStaticField=30592,
                      kAlexstrasza=32295, kSkytalon=30161, kGiftN=193905, kGiftH=193967, kHeartN=194158, kHeartH=194159 };
    struct Pos { float x,y,z,o; };
    static constexpr Pos kCenter={754.395f,1301.27f,266.10f,0.f};
    static constexpr Pos kVortexPos={754.393f,1301.27f,292.91f,0.f};
    static constexpr Pos kFourSides[4]={{686.417f,1235.52f,288.17f,float(M_PI)/4.f},{828.182f,1379.05f,288.17f,5.f*float(M_PI)/4.f},
                                         {681.278f,1375.796f,288.17f,7.f*float(M_PI)/4.f},{821.182f,1235.42f,288.17f,3.f*float(M_PI)/4.f}};
    static constexpr Pos kPhase2North={837.22f,1301.676f,296.10f,float(M_PI)};
    static constexpr Pos kGiftPos={773.98f,1285.97f,266.254f,0.f};
    static constexpr Pos kHeartPos={773.98f,1275.97f,266.254f,0.f};
    static constexpr uint32_t kIntroIntervals[5]={18000,19000,21000,18000,15000};
    /// A carried damage at a character, or at the Wyrmrest Skytalon it rides (the unit a creature can hit in phase three:
    /// a vehicle's passenger is no attack target of its own).
    static void damageRider(LocalCreatureAI& ai,LocalRealmPlayer& p,uint32_t spell,uint32_t school,uint32_t amount) {
        if(p.vehicleGuid)if(auto* hull=ai.creatureUnit(p.vehicleGuid);hull&&!hull->dead) {
            ai.g.damageNpcByNpc(*hull,ai.me(),amount,LocalMeleeOutcome::Hit,ai.players());
            return;
        }
        osony::carriedDamage(ai,p,spell,school,amount,amount);
    }
    /// The Skytalon a character rides in phase three and after Malygos (spell_wyrmrest_skytalon_summon_red_dragon_buddy /
    /// npc_eoe_wyrmrest_skytalon::IsSummonedBy): summoned at the character, the character boards it (queued for the next
    /// tick instead of 2 s later).
    static LocalRealmNpc* summonSkytalon(Impl& g,const LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
        if(p.dead||!p.health||p.vehicleGuid||g.pendingVehicleBoards.size()>=64)return nullptr;
        auto* sky=g.npcSummonAt(p.mapId,p.instanceId,0,kSkytalon,p.x,p.y,p.z+2.f,p.orientation,kLocalSummonManual,0,0,players);
        if(!sky)return nullptr;
        g.ensureCreatureAI(*sky,players);
        if(sky->vehicleId&&sky->vehicleSeatCount)g.pendingVehicleBoards.push_back({p.guid,sky->guid});
        return sky;
    }
};

// port 28859 boss_malygos Northrend/Nexus/EyeOfEternity/boss_malygos.cpp
// Malygos. Reset: invincible (1 health at most lost), not attackable and pacified, flying. Out of combat his intro
// lines (every 18 / 19 / 21 / 18 / 15 s, from 15 s) and his flight: every 25 s to one of the four sides, where a Portal
// (30118, 13 s) 75 yd ahead takes his Portal Beam (56046). The Focusing Iris starts the fight (his attack at the nearest
// character). JustEngagedWith: his phase one line; he flies 35 yd from the center at the sides' height, lands, and fights:
// Berserk at 10 min, Arcane Breath at 9-12 s (12-15 s), Arcane Storm at 2-5 s (10-15 s), a Power Spark with its Portal at a
// random side at 10-15 s (20-30 s), Vortex at 30 s (60 s): his Magic Blast line, the sparks stop, he takes off 20 yd, flies to
// the vortex point, casts Vortex and lands at the center when it ends, everything but Berserk delayed 25 s. At 50 % phase
// two: his line, to the center, 32 yd up; 22.5 s later his phase two line, not attackable, to the north spot; the Nexus Lords
// (2) and Scions of Eternity (4) on Hover Disks around the center, Arcane Storm at 12-15 s, Arcane Overload at a random spot
// 5-30 yd from the center every 15 s (then 3 s later his circles go on: 0.5 rad around at the north spot's distance), Surge of
// Power at 55 s (65 s: to 10 yd off the center, the warning, 1.5 s later Surge of Power at a Surge of Power creature at the
// center with his line), every 3 s the trash check: all dead - his phase two end line, 70 yd up, Destroy Platform 10 s later
// and 2 s later down to 5 yd under the center, a Wyrmrest Skytalon for each living character, his zone combat and 3 s later
// his phase three intro line; reached, 6 s later phase three: attackable but pacified and rooted, Arcane Pulse every 3 s,
// Static Field at a random target at 1-4 s (12 s), Surge of Power at 4-7 s (7 s), Arcane Storm at 12-15 s. Power Spark's buff
// at him: his spark line (none while the health check is locked, the buff then removed). Kill lines per phase; death line.
// Deviations:
//  * Vortex: the characters' Vortex vehicles (Vortex 55853 at the Vortex triggers 30090, spell_malygos_vortex_dummy /
//    _visual, refused) are not boarded - for Vortex Visual's 10 s every character takes Vortex 56256's 2000 arcane each second
//    where it stands (the lift and spin are not shown); Vortex 56237 is cast at him (its visual 55873 is refused).
//  * Phase three Surge of Power 57407 / 60936 (spell_eoe_ph3_surge_of_power, refused) is carried: 3 s after the warning, six
//    hits of 12000 arcane every 0.5 s at the target's Skytalon (or the character). Static Field 57430 (unsupported) is carried
//    as its Static Field's aura: Static Field 57429 (9425 arcane within 30 yd of the spot) every second for 20 s.
//  * The Hover Disk passengers ride by the realm's accessory seats (vehicleRiders), the disk carrying its rider; a character
//    cannot board a disk freed by its rider's death (Hover Disk 30248 has no click spell in the realm's vehicle catalog).
//  * Phase two Surge of Power 56505 (unsupported effects: a channel at the Surge of Power creature) is carried as its
//    periodic trigger: for its 5 s, Surge of Power 56548 (5000 arcane) at every character each second (an Arcane Overload's
//    Arcane Barrier 56438 still lessens it where the realm applies that aura).
//  * Arcane Pulse 57432 (refused: its target condition, the Wyrmrest Skytalons only) is carried: 28275 at each Skytalon
//    within 30 yd of him every 3 s.
//  * Arcane Overload's damage 56431 (refused: a spell script or condition) is carried at the Arcane Overload's summon: 4713
//    arcane within 10 yd of it (its knockback 98 not applied).
//  * The 25-player Surge of Power selector (60939) and the timed achievement are not run.
// P20 LAN272 the zone light overrides (Map::SetZoneOverrideLight of AREA_EYE_OF_ETERNITY 4500, the map's one zone): Arcane Runes
// 1824 (5 s) at the phase two height, Change Dimensions 1823 (2 s) 1 s after the trash, Obscure Space 1822 (1 s) with Destroy
// Platform, Obscure Arcane Runes 1825 (1 s) at phase three, the map's default (0, 1 s) at his evade.
struct PortMalygos : LocalBossAI {
    enum : uint32_t { kBerserk=64238,kArcaneBreath=56272,kArcaneStorm=61693,kVortex=56237,kVortexDamageCarried=56256,
                      kArcaneOverload=56430,kArcaneOverloadDamageCarried=56431,kArcaneOverloadAura=56432,kSurgeOfPowerDamageCarried=56548,
                      kDestroyPlatformEffect=59099,kDestroyPlatformVisual=59084,kArcanePulseCarried=57432,kSurgeCarried=57407,
                      kStaticFieldCarried=57429,kPortalBeam=56046,kPowerSparkBuff=56152 };
    enum : uint8_t { kSayIntro=0,kSayPhase1=1,kSayDeepBreath=2,kSaySlayP1=3,kSayEndP1=4,kSayPhase2=5,kSayAntimagicShell=6,
                     kSayMagicBlast=7,kSaySlayP2=8,kSayEndP2=9,kSayIntroPhase3=10,kSayPhase3=11,kEmoteSurgeP2=12,kSaySurge=13,
                     kSayBuffedBySpark=14,kSaySlayP3=15,kSayCastingP3=16,kSayDeath=17,kEmoteSurgeP3=18,kEmoteBerserk=19 };
    enum : uint32_t { kPointSide0=0,kPointCenterAir=4,kPointLand=5,kPointVortexTakeoff=6,kPointVortexCenter=7,kPointVortexLand=8,
                      kPointCenterGroundPh2=9,kPointCenterAirPh2=10,kPointCirclePh2=11,kPointSurgeCenter=12,kPointStartPh3=13,
                      kPointPh3Fight=14 };
    enum : uint32_t { evIntroMoveCenter=1,evIntroLand,evStartFight,evBerserk,evArcaneBreath,evArcaneStorm,evPowerSpark,evVortex0,
                      evVortexFly,evVortexReal,evVortexLand0,evVortexLand1,evPhase2,evPhase2FlyUp,evPhase2Side,evCheckTrash,
                      evArcaneOverload,evCircles,evMoveSurge,evSurgeWarning,evSurge,evDestroyPlatform,evPh3Position,evPh3,
                      evPh3Intro,evArcanePulse,evStaticField,evPh3Surge,evLightDimensionChange /* P20 LAN272 */ };
    enum : uint8_t { kPhaseOne=1,kPhaseTwo=2,kPhaseThree=3 };
    struct Field { float x,y,z; uint32_t remainingMs=20000,tickMs=1000; };
    uint32_t timer1=0,timer2=0,vortexMs=0,vortexTickMs=0,surgeP2Ms=0,surgeP2TickMs=0; uint8_t introCounter=0;
    bool lockHealth=false,executingVortex=false;
    uint64_t surgeTarget=0; uint32_t surgeDelayMs=0,surgeTickMs=0; uint8_t surgeHits=0;
    std::vector<Field> fields;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        if(engaged()||me().dead)return;
        setInstanceCriteria(7174,7175,false); // 4.1899 SetBossState(NOT_STARTED): _pokeAchievementValid = false
        events.reset();
        timer1=eoe::kIntroIntervals[4];timer2=25000;introCounter=0;lockHealth=false;executingVortex=false;
        vortexMs=0;surgeP2Ms=0;surgeTarget=0;surgeDelayMs=0;surgeHits=0;fields.clear();
        invincible=true;
        setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagPacified,true);setUnitFlag(kLocalUnitFlagDisableMove,false);
        setCombatMovement(true);setReactState(2);sightAggro=false;
    }
    void moveTo(uint32_t id,const eoe::Pos& p){movePoint(id,p.x,p.y,p.z);}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        switch(id) {
            case 0:case 1:case 2:case 3:{
                const float a=me().orientation;
                if(auto* portal=summon(eoe::kPortal,me().x+std::cos(a)*75.f,me().y+std::sin(a)*75.f,me().z,eoe::kFourSides[id].o,kLocalSummonTimed,13000))
                    doCast(portal->guid,kPortalBeam);
                timer2=15000;break;}
            case kPointCenterAir:events.reschedule(evIntroLand,0,1);break;
            case kPointVortexCenter:stopMoving();events.reschedule(evVortexReal,0,1);break;
            case kPointCenterGroundPh2:events.reschedule(evPhase2FlyUp,0,1);break;
            case kPointCenterAirPh2:setZoneOverrideLight(1824,5000);break; // P20 LAN272 LIGHT_ARCANE_RUNES
            case kPointCirclePh2:events.reschedule(evCircles,0,1);break;
            case kPointSurgeCenter:events.reschedule(evSurgeWarning,0,1);break;
            case kPointLand:events.reschedule(evStartFight,0,1);break;
            case kPointVortexTakeoff:events.reschedule(evVortexFly,0,1);break;
            case kPointVortexLand:events.reschedule(evVortexLand1,0,1);break;
            case kPointPh3Fight:events.reschedule(evPh3,6000,1);break;
            default:break;
        }
    }
    /// npc_power_spark's Power Spark (56152) at him: SpellHit.
    void sparkBuff() {
        if(!lockHealth)talk(kSayBuffedBySpark);
        else removeAurasDueToSpell(kPowerSparkBuff);
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        { // 4.1899 SetBossState(IN_PROGRESS): A Poke in the Eye - fewer than 9 (10 player) / 21 (25 player) characters. The DONE
          // clearing is left out: the local kill credit commits after his death.
            uint32_t n=0;
            for(auto* p:players())if(p&&p->mapId==me().mapId&&p->instanceId==me().instanceId)++n;
            setInstanceCriteria(7174,7175,n<(spawnMode()==0?9u:21u));
        }
        events.reset();
        talk(kSayPhase1);
        events.reschedule(evIntroMoveCenter,0,1);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(!lockHealth&&healthBelowPctDamaged(50,damage)){lockHealth=true;events.reschedule(evPhase2,0,1);}
    }
    void killedUnit(uint64_t victim) override {
        if(victim==guid||!playerUnit(victim))return;
        talk(events.isInPhase(kPhaseOne)?kSaySlayP1:events.isInPhase(kPhaseTwo)?kSaySlayP2:kSaySlayP3);
    }
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);talk(kSayDeath);fields.clear();}
    void justSummoned(LocalRealmNpc& s) override {
        LocalBossAI::justSummoned(s);
        if(s.entry==eoe::kArcaneOverload) { // JustSummoned: Arcane Overload's damage; 45 s (its summon's time)
            osony::carriedDamageAround(*this,s.x,s.y,s.z,10.f,kArcaneOverloadDamageCarried,64,4713,4713);
            castSpellBy(s,s.guid,kArcaneOverloadAura,true);
        }
    }
    void moveInLineOfSight(uint64_t) override {}
    void enterEvadeMode() override {setZoneOverrideLight(0,1000);setUnitFlag(kLocalUnitFlagDisableMove,false);LocalBossAI::enterEvadeMode();} // P20 LAN272 LIGHT_GET_DEFAULT_FOR_MAP
    void introSpeech(uint32_t diff) {
        if(engaged()||me().dead)return;
        if(timer1<=diff){talk(kSayIntro);timer1=eoe::kIntroIntervals[introCounter];if(++introCounter>=5)introCounter=0;}
        else timer1-=diff;
        if(timer2) {
            if(timer2<=diff){timer2=0;const uint32_t s=urand(0,3);moveTo(kPointSide0+s,eoe::kFourSides[s]);}
            else timer2-=diff;
        }
    }
    void updateAI(uint32_t diff) override {
        introSpeech(diff);
        updateCarried(diff);
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()){executeEvent(id);if(casting())return;}
        if(!events.isInPhase(kPhaseThree))doMeleeAttackIfReady();
    }
    void updateCarried(uint32_t diff) {
        if(vortexMs) {
            if(vortexTickMs<=diff){vortexTickMs+=1000;for(auto* p:osony::instancePlayers(*this))osony::carriedDamage(*this,*p,kVortexDamageCarried,64,2000,2000);}
            vortexTickMs-=std::min(vortexTickMs,diff);
            if(vortexMs<=diff){vortexMs=0;events.reschedule(evVortexLand0,0,1);} // Vortex Visual's removal (spell_malygos_vortex_visual)
            else vortexMs-=diff;
        }
        if(surgeP2Ms) { // Surge of Power 56505's channel: 56548 every second
            if(surgeP2TickMs<=diff){surgeP2TickMs+=1000;for(auto* p:osony::instancePlayers(*this))osony::carriedDamage(*this,*p,kSurgeOfPowerDamageCarried,64,5000,5000);}
            surgeP2TickMs-=std::min(surgeP2TickMs,diff);
            surgeP2Ms=surgeP2Ms>diff?surgeP2Ms-diff:0;
        }
        if(surgeTarget) {
            if(surgeDelayMs>diff)surgeDelayMs-=diff;
            else {
                surgeDelayMs=0;
                if(surgeTickMs<=diff) {
                    surgeTickMs+=500;
                    if(auto* p=playerUnit(surgeTarget);p&&!p->dead)eoe::damageRider(*this,*p,kSurgeCarried,64,12000);
                    if(++surgeHits>=6)surgeTarget=0;
                }
                surgeTickMs-=std::min(surgeTickMs,diff);
            }
        }
        for(auto& f:fields) {
            if(f.tickMs<=diff) {
                f.tickMs+=1000;
                for(auto* p:osony::instancePlayers(*this))if(distance2(p->x,p->y,p->z,f.x,f.y,f.z)<=30.f*30.f)eoe::damageRider(*this,*p,kStaticFieldCarried,64,9425);
            }
            f.tickMs-=std::min(f.tickMs,diff);
            f.remainingMs=f.remainingMs>diff?f.remainingMs-diff:0;
        }
        std::erase_if(fields,[](const Field& f){return !f.remainingMs;});
    }
    void spawnTrash() {
        const uint8_t lords=raidMode<uint8_t>(2,4),scions=raidMode<uint8_t>(4,8);
        const auto mount=[&](uint32_t entry,float dist,float angle) {
            auto* disk=summon(eoe::kHoverDisk,eoe::kCenter.x+std::cos(angle)*dist,eoe::kCenter.y+std::sin(angle)*dist,eoe::kCenter.z+30.f,0.f,kLocalSummonManual,0);
            if(!disk)return;
            auto* rider=summon(entry,disk->x,disk->y,disk->z,0.f,kLocalSummonManual,0);
            if(!rider)return;
            g.vehicleRiders.push_back({disk->guid,rider->guid,0,false,0.f,0.f,0.f});
            doActionOf(*disk,1); // ACTION_DISK_START_MOVING
        };
        for(uint8_t i=0;i<lords;++i)mount(eoe::kNexusLord,22.f,float(M_PI)/2.f+float(i)/float(lords)*2.f*float(M_PI));
        for(uint8_t i=0;i<scions;++i)mount(eoe::kScion,30.f,float(i)/float(scions)*2.f*float(M_PI));
    }
    void executeEvent(uint32_t id) override {
        auto& m=me();
        switch(id) {
            case evBerserk:doCastSelf(kBerserk,true);talk(kEmoteBerserk);break;
            case evIntroMoveCenter:{
                despawnSummons();interruptNonMeleeSpells();removeAllAuras();
                const float a=std::atan2(m.y-eoe::kCenter.y,m.x-eoe::kCenter.x);
                movePoint(kPointCenterAir,eoe::kCenter.x+std::cos(a)*35.f,eoe::kCenter.y+std::sin(a)*35.f,eoe::kFourSides[0].z);
                break;}
            case evIntroLand:movePoint(kPointLand,m.x,m.y,eoe::kCenter.z);break;
            case evStartFight:
                stopTimedAchievement(20387);startTimedAchievement(20387); // 4.1895 EVENT_START_FIGHT: You Don't Have an Eternity
                setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagPacified,false);
                if(const uint64_t t=selectNearbyPlayer(250.f))attackStart(m,t);
                events.setPhase(kPhaseOne);
                events.reschedule(evBerserk,600000,0);
                events.reschedule(evArcaneBreath,urand(9000,12000),1);
                events.reschedule(evArcaneStorm,urand(2000,5000),1);
                events.reschedule(evPowerSpark,urand(10000,15000),1);
                events.reschedule(evVortex0,30000,1);
                break;
            case evArcaneBreath:if(!executingVortex)doCastVictim(kArcaneBreath);events.repeat(urand(12000,15000));break;
            case evArcaneStorm:if(!executingVortex)doCastSelf(kArcaneStorm,true);events.repeat(urand(10000,15000));break;
            case evPowerSpark:{
                const auto& p=eoe::kFourSides[urand(0,3)];
                if(auto* portal=summon(eoe::kPortal,p.x,p.y,p.z,p.o,kLocalSummonTimed,6000))castSpellBy(*portal,portal->guid,kPortalBeam);
                if(auto* spark=summon(eoe::kPowerSpark,p.x,p.y,p.z,p.o,kLocalSummonManual,0)){doActionOf(*spark,1);talkBy(*spark,0);}
                events.repeat(urand(20000,30000));break;}
            case evVortex0:
                executingVortex=true;lockHealth=true;
                talk(kSayMagicBlast);
                for(const uint64_t s:summons)if(auto* sp=creatureUnit(s);sp&&sp->entry==eoe::kPowerSpark)doActionOf(*sp,2); // ACTION_POWER_SPARK_STOP
                setUnitFlag(kLocalUnitFlagPacified,true);setCombatMovement(false);stopMoving();
                movePoint(kPointVortexTakeoff,m.x,m.y,eoe::kCenter.z+20.f);
                events.delayEvents(25000,1);
                break;
            case evVortexFly:setReactState(0);moveTo(kPointVortexCenter,eoe::kVortexPos);break;
            case evVortexReal:doCastSelf(kVortex,true);vortexMs=10000;vortexTickMs=1000;break;
            case evVortexLand0:moveTo(kPointVortexLand,eoe::kCenter);break;
            case evVortexLand1:
                executingVortex=false;lockHealth=false;
                for(const uint64_t s:summons)if(auto* sp=creatureUnit(s);sp&&sp->entry==eoe::kPowerSpark)doActionOf(*sp,1);
                setUnitFlag(kLocalUnitFlagPacified,false);setReactState(2);setCombatMovement(true);
                events.reschedule(evVortex0,60000,1);
                break;
            case evPhase2:
                events.setPhase(kPhaseTwo);
                talk(kSayEndP1);
                setUnitFlag(kLocalUnitFlagPacified,true);setCombatMovement(false);stopMoving();
                vortexMs=0;
                moveTo(kPointCenterGroundPh2,eoe::kCenter);
                events.cancelGroup(1);
                break;
            case evPhase2FlyUp:
                movePoint(kPointCenterAirPh2,m.x,m.y,m.z+32.f);
                events.reschedule(evPhase2Side,22500,1);
                break;
            case evPhase2Side:
                talk(kSayPhase2);
                setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagPacified,true);
                moveTo(kPointCirclePh2,eoe::kPhase2North);
                events.reschedule(evArcaneStorm,urand(12000,15000),1);
                events.reschedule(evArcaneOverload,8000,1);
                events.reschedule(evMoveSurge,55000,1);
                events.reschedule(evCheckTrash,3000,1);
                spawnTrash();
                break;
            case evArcaneOverload:{
                stopMoving();
                const float d=float(urand(5,30)),a=float(urand(0,628))/100.f;
                const float x=eoe::kCenter.x+std::cos(a)*d,y=eoe::kCenter.y+std::sin(a)*d;
                setFacing(std::atan2(y-m.y,x-m.x));
                if(auto* o=summon(eoe::kArcaneOverload,x,y,eoe::kCenter.z+1.5f,0.f,kLocalSummonTimed,45000))doCast(o->guid,kArcaneOverload,true);
                events.repeat(15000);
                events.reschedule(evCircles,3000,1);
                break;}
            case evCircles:{
                const float a=std::atan2(m.y-eoe::kCenter.y,m.x-eoe::kCenter.x)+0.5f;
                const float d=std::hypot(eoe::kPhase2North.x-eoe::kCenter.x,eoe::kPhase2North.y-eoe::kCenter.y);
                movePoint(kPointCirclePh2,eoe::kCenter.x+std::cos(a)*d,eoe::kCenter.y+std::sin(a)*d,eoe::kPhase2North.z);
                break;}
            case evMoveSurge:{
                talk(kSayDeepBreath);
                const float a=std::atan2(m.y-eoe::kCenter.y,m.x-eoe::kCenter.x);
                stopMoving();
                movePoint(kPointSurgeCenter,eoe::kCenter.x+std::cos(a)*10.f,eoe::kCenter.y+std::sin(a)*10.f,eoe::kPhase2North.z);
                events.cancelGroup(1);
                break;}
            case evSurgeWarning:talk(kEmoteSurgeP2);events.reschedule(evSurge,1500,1);break;
            case evSurge:
                if(summon(eoe::kSurgeOfPower,eoe::kCenter.x,eoe::kCenter.y,eoe::kCenter.z,0.f,kLocalSummonTimed,10000)){surgeP2Ms=5000;surgeP2TickMs=1000;}
                talk(kSaySurge);
                events.reschedule(evCircles,10000,1);
                events.reschedule(evArcaneStorm,urand(17000,25000),1);
                events.reschedule(evArcaneOverload,16000,1);
                events.reschedule(evMoveSurge,65000,1);
                events.reschedule(evCheckTrash,3000,1);
                break;
            case evCheckTrash:
                if(findNearestCreature(eoe::kScion,250.f)||findNearestCreature(eoe::kNexusLord,250.f)){events.repeat(3000);break;}
                events.cancelGroup(1);
                despawnSummons();
                talk(kSayEndP2);
                stopMoving();
                movePoint(kPointStartPh3,eoe::kCenter.x,eoe::kCenter.y,eoe::kCenter.z+70.f);
                events.reschedule(evLightDimensionChange,1000,1); // P20 LAN272
                events.reschedule(evDestroyPlatform,10000,1);
                break;
            case evLightDimensionChange:setZoneOverrideLight(1823,2000);break; // P20 LAN272 LIGHT_CHANGE_DIMENSIONS
            case evDestroyPlatform:
                setZoneOverrideLight(1822,1000); // P20 LAN272 LIGHT_OBSCURE_SPACE
                if(auto* t=summon(eoe::kTrigger,eoe::kCenter.x,eoe::kCenter.y,eoe::kCenter.z,0.f,kLocalSummonTimed,3000)) {
                    castSpellBy(*t,t->guid,kDestroyPlatformVisual,true);castSpellBy(*t,t->guid,kDestroyPlatformEffect);
                }
                events.reschedule(evPh3Position,2000,1);
                break;
            case evPh3Position:
                movePoint(kPointPh3Fight,eoe::kCenter.x,eoe::kCenter.y,eoe::kCenter.z-5.f);
                resetAllThreat();
                for(auto* p:osony::instancePlayers(*this))eoe::summonSkytalon(g,*p,players());
                doZoneInCombat();
                events.reschedule(evPh3Intro,3000,1);
                break;
            case evPh3Intro:talk(kSayIntroPhase3);break;
            case evPh3:
                events.setPhase(kPhaseThree);
                invincible=false;
                setZoneOverrideLight(1825,1000); // P20 LAN272 LIGHT_OBSCURE_ARCANE_RUNES
                setUnitFlag(kLocalUnitFlagNotSelectable,false);
                setUnitFlag(kLocalUnitFlagPacified|kLocalUnitFlagDisableMove,true);
                events.reschedule(evArcanePulse,0,1);
                events.reschedule(evStaticField,urand(1000,4000),1);
                events.reschedule(evPh3Surge,urand(4000,7000),1);
                events.reschedule(evArcaneStorm,urand(12000,15000),1);
                break;
            case evArcanePulse: // Arcane Pulse 57432 (its condition: only the Wyrmrest Skytalons) within 30 yd
                for(auto* sky:creaturesWithEntryInRange(eoe::kSkytalon,30.f))if(!sky->dead)g.damageNpcByNpc(*sky,m,28275,LocalMeleeOutcome::Hit,players());
                events.repeat(3000);break;
            case evStaticField:
                if(const uint64_t t=selectTarget(Select::Random,0,200.f,false)) {
                    float x=0,y=0,z=0;
                    unitPosition(t,x,y,z);
                    if(auto* p=playerUnit(t);p&&p->vehicleGuid)if(auto* hull=creatureUnit(p->vehicleGuid)){x=hull->x;y=hull->y;z=hull->z;}
                    setFacing(std::atan2(y-m.y,x-m.x));
                    fields.push_back({x,y,z});
                }
                events.repeat(12000);
                break;
            case evPh3Surge:
                if(const uint64_t t=selectTarget(Select::Random,0,0.f,true)) {
                    talk(kEmoteSurgeP3,t);
                    surgeTarget=t;surgeDelayMs=3000;surgeTickMs=0;surgeHits=0;
                }
                events.repeat(7000);
                break;
            default:break;
        }
    }
};

// port 30084 npc_power_spark Northrend/Nexus/EyeOfEternity/boss_malygos.cpp
// the Power Spark (NullCreatureAI). ACTION_POWER_SPARK_FOLLOW: every 2 s it moves to Malygos (it waits while he holds
// Vortex); ACTION_POWER_SPARK_STOP: it halts. Every second within 12 yd of Malygos it casts Power Spark (56152) at him and
// goes. A killing blow: no death - it sinks to the platform, not selectable, not attackable, rooted, its visual gone, Power
// Spark's ground buff (55852) on it, gone 60 s later.
// Deviation: the visual (55845) is put on at its reset.
struct PortPowerSpark : LocalCreatureAI {
    enum : uint32_t { kVisual=55845,kGroundBuff=55852,kMalygosBuff=56152 };
    uint32_t checkMs=1000,moveMs=0,despawnMs=0; bool grounded=false;
    PortPowerSpark(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n){}
    void reset() override {setReactState(0);sightAggro=false;if(!grounded)addAura(kVisual,guid);}
    void doAction(int32_t action) override {
        if(action==1)moveMs=1;
        else if(action==2){moveMs=0;stopMoving();}
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(damage<me().health)return;
        damage=0;
        if(grounded)return;
        grounded=true;moveMs=0;
        movePoint(0,me().x,me().y,eoe::kCenter.z);
        setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable|kLocalUnitFlagDisableMove,true);
        removeAurasDueToSpell(kVisual);
        doCastSelf(kGroundBuff,true);
        despawnMs=60000;
    }
    void updateAI(uint32_t diff) override {
        if(grounded) {
            if(despawnMs<=diff){despawnMs=0;despawnOrUnsummon(me());}else despawnMs-=diff;
            return;
        }
        auto* mal=findNearestCreature(eoe::kMalygos,500.f);
        if(checkMs<=diff) {
            checkMs=1000;
            if(mal&&distance2(me().x,me().y,me().z,mal->x,mal->y,mal->z)<=12.f*12.f) {
                doCast(mal->guid,kMalygosBuff,true);
                if(auto* ai=dynamic_cast<PortMalygos*>(g.bindAI(*mal,players())))ai->sparkBuff();
                despawnOrUnsummon(me());
                return;
            }
        } else checkMs-=diff;
        if(!moveMs)return;
        if(moveMs<=diff) {
            moveMs=2000;
            if(mal) {
                const auto* ai=dynamic_cast<PortMalygos*>(g.creatureAI(*mal));
                if(ai&&ai->vortexMs)stopMoving();
                else movePoint(0,mal->x,mal->y,mal->z);
            }
        } else moveMs-=diff;
    }
};

// port 30245 npc_nexus_lord Northrend/Nexus/EyeOfEternity/boss_malygos.cpp
// the Nexus Lord (on its Hover Disk): passive, Teleport Visual (41232) at once. Engaged: zone combat, Arcane Shock at
// its victim at 3-10 s (10-15 s). While engaged, every second a victim out of melee reach brings its disk to a point 1.5 yd
// from the victim. Its death frees the disk.
// Deviation: Haste 57060 (unsupported effects: MOD_MELEE_HASTE with its mechanic immunities) is not cast.
struct PortNexusLord : LocalCreatureAI {
    enum : uint32_t { kTeleportVisual=41232,kArcaneShock=57058 };
    uint32_t chaseMs=0; bool started=false,visual=false;
    PortNexusLord(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n){scheduler.setValidator([this]{return !casting();});}
    void reset() override {setReactState(0);setCombatMovement(false);if(!visual){visual=true;doCastSelf(kTeleportVisual,true);}}
    void justEngagedWith(uint64_t) override {
        if(started)return;
        started=true;doZoneInCombat();
        scheduler.schedule(3000,10000,[this](LocalTaskContext& c){doCastVictim(kArcaneShock);c.repeat(10000,15000);});
    }
    LocalRealmNpc* disk() {
        for(const auto& r:g.vehicleRiders)if(r.rider==guid)return creatureUnit(r.vehicle);
        return nullptr;
    }
    void justDied(uint64_t) override {std::erase_if(g.vehicleRiders,[&](const auto& r){return r.rider==guid;});}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(chaseMs<=diff) {
            chaseMs=1000;
            float x,y,z;
            if(!withinMeleeRange(victim())&&unitPosition(victim(),x,y,z))if(auto* d=disk()) {
                const float a=std::atan2(me().y-y,me().x-x);
                g.npcMovePoint(*d,0,x+std::cos(a)*1.5f,y+std::sin(a)*1.5f,z);
            }
        } else chaseMs-=diff;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// port 30249 npc_scion_of_eternity Northrend/Nexus/EyeOfEternity/boss_malygos.cpp
// the Scion of Eternity (on its Hover Disk): passive, no attack of its own, Teleport Visual at once; at 20-25 s
// (5-8 s) Arcane Barrage at a random living character that rides no vehicle. Its death frees the disk.
// Deviation: Arcane Barrage 56397 (a spell group / link refusal; its SCRIPT_EFFECT casts the damage at the target) is carried
// as its hit: arcane at 2775-3225 (the 10-player triggered damage spell's points), no knockback.
struct PortScionOfEternity : LocalCreatureAI {
    enum : uint32_t { kTeleportVisual=41232,kArcaneBarrageCarried=56397 };
    bool visual=false;
    PortScionOfEternity(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n){
        scheduler.schedule(20000,25000,[this](LocalTaskContext& c){
            std::vector<LocalRealmPlayer*> free;
            for(auto* p:osony::instancePlayers(*this))if(!p->vehicleGuid)free.push_back(p);
            if(!free.empty())osony::carriedDamage(*this,*free[urand(0,uint32_t(free.size()-1))],kArcaneBarrageCarried,64,2775,3225);
            c.repeat(5000,8000);
        });
    }
    void reset() override {setReactState(0);sightAggro=false;if(!visual){visual=true;doCastSelf(kTeleportVisual,true);}}
    void moveInLineOfSight(uint64_t) override {}
    void justDied(uint64_t) override {std::erase_if(g.vehicleRiders,[&](const auto& r){return r.rider==guid;});}
    void updateAI(uint32_t diff) override {if(!casting())scheduler.update(diff);}
};

// port 30248 npc_hover_disk Northrend/Nexus/EyeOfEternity/boss_malygos.cpp
// the Hover Disk (VehicleAI). ACTION_DISK_START_MOVING: with a Nexus Lord aboard it flies 0.5 rad around the center
// at 22 yd, 4 yd lower each leg down to the platform; there the lord attacks the nearest character within 100 yd. With a
// Scion aboard it circles 0.3 rad per leg at 30 yd, 2 yd lower each leg down to 20 yd over the platform. Its passenger's
// death: it lands (267.24) friendly and immune to creatures.
// Deviations: the speeds (1.5 / 0.6 run and flight multipliers) are the realm's; a character never boards it (see Malygos).
struct PortHoverDisk : LocalCreatureAI {
    enum : uint32_t { kPointLord=16,kPointScion=15 };
    bool landed=false,carried=false;
    PortHoverDisk(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n){}
    void reset() override {setReactState(0);sightAggro=false;}
    LocalRealmNpc* passenger() {
        for(const auto& r:g.vehicleRiders)if(r.vehicle==guid)return creatureUnit(r.rider);
        return nullptr;
    }
    void moveInLineOfSight(uint64_t) override {}
    void doAction(int32_t action) override {
        if(action!=1)return;
        auto* pass=passenger();if(!pass)return;
        carried=true;
        const float a=std::atan2(me().y-eoe::kCenter.y,me().x-eoe::kCenter.x);
        if(pass->entry==eoe::kNexusLord) {
            const float na=a-0.5f,nz=std::max(eoe::kCenter.z,me().z-4.f);
            movePoint(kPointLord,eoe::kCenter.x+std::cos(na)*22.f,eoe::kCenter.y+std::sin(na)*22.f,nz);
        } else if(pass->entry==eoe::kScion) {
            const float na=a-0.3f,nz=std::max(eoe::kCenter.z+20.f,me().z-2.f);
            movePoint(kPointScion,eoe::kCenter.x+std::cos(na)*30.f,eoe::kCenter.y+std::sin(na)*30.f,nz);
        }
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        if(id==kPointLord) {
            if(me().z>eoe::kCenter.z+2.f){doAction(1);return;}
            if(auto* lord=passenger();lord&&!lord->dead) {
                lord->npcReactState=2;
                LocalRealmPlayer* best=nullptr;float bestD=100.f*100.f;
                for(auto* p:osony::instancePlayers(*this))if(const float d=distance2(p->x,p->y,p->z,lord->x,lord->y,lord->z);d<=bestD){best=p;bestD=d;}
                if(best)attackStart(*lord,best->guid);
            }
        } else if(id==kPointScion)doAction(1);
    }
    void updateAI(uint32_t) override {
        if(landed||!carried||passenger())return;
        landed=true;stopMoving();movePoint(0,me().x,me().y,267.24f);
        setUnitFlag(kLocalUnitFlagImmuneToNpc,true);setUnitFlag(kLocalUnitFlagNotSelectable,false);setFaction(35);
    }
};

// port 32295 npc_alexstrasza Northrend/Nexus/EyeOfEternity/boss_malygos.cpp
// Alexstrasza the Life-Binder (summoned at Malygos' death): flying; 9 s later Alexstrasza's Gift at the gift spot, the
// gift chest (193905 / 193967) and the Heart of Magic (194158 / 194159) there, her first line; 6 s later her second, 5 s
// later her third, 22 s later her fourth.
// Deviation: Alexstrasza's Gift 61028 (unsupported effects: its visual) is not cast; the chests are the creature's summoned
// objects without a loot recipient of their own (SetLootRecipient(map)).
struct PortAlexstraszaEoe : LocalCreatureAI {
    PortAlexstraszaEoe(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n){
        scheduler.schedule(9000,[this](LocalTaskContext&){
            const bool heroic=raidMode<bool>(false,true);
            g.summonObject(me(),heroic?eoe::kGiftH:eoe::kGiftN,eoe::kGiftPos.x,eoe::kGiftPos.y,eoe::kGiftPos.z,0.f,0,false,0,0,players());
            g.summonObject(me(),heroic?eoe::kHeartH:eoe::kHeartN,eoe::kHeartPos.x,eoe::kHeartPos.y,eoe::kHeartPos.z,0.f,0,false,0,0,players());
            talk(0);
            scheduler.schedule(6000,[this](LocalTaskContext&){
                talk(1);
                scheduler.schedule(5000,[this](LocalTaskContext&){
                    talk(2);
                    scheduler.schedule(22000,[this](LocalTaskContext&){talk(3);});
                });
            });
        });
    }
    void reset() override {setReactState(0);sightAggro=false;}
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
};

// port 30161 npc_eoe_wyrmrest_skytalon Northrend/Nexus/EyeOfEternity/boss_malygos.cpp
// the Wyrmrest Skytalon (VehicleAI; boarded by eoe::summonSkytalon): flying; its character leaving it, or its death,
// despawns it at once.
// Deviation: the display swap that hides the falling animation (11686) is not made.
struct PortEoeWyrmrestSkytalon : LocalCreatureAI {
    PortEoeWyrmrestSkytalon(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n){}
    void reset() override {setReactState(0);sightAggro=false;}
    void moveInLineOfSight(uint64_t) override {}
    void passengerBoarded(uint64_t who,bool apply) override {
        if(!apply&&playerUnit(who)&&!me().dead)despawnOrUnsummon(me());
    }
    void justDied(uint64_t) override {despawnOrUnsummon(me());}
    void updateAI(uint32_t) override {}
};

/// 4.1662 the Focusing Iris (193958 / 193960, event 20711: instance_eye_of_eternity::ProcessEvent EVENT_IRIS_ACTIVATED):
/// Malygos attacks the nearest character within 250 yd.
void eyeOfEternityIrisUsed(LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    if(p.mapId!=eoe::kMap||!p.instanceId)return;
    for(auto& m:npcs)if(m.entry==eoe::kMalygos&&m.mapId==p.mapId&&m.instanceId==p.instanceId&&!m.dead&&!m.npcUnsummoned&&!m.npcDespawned) {
        if(auto* ai=dynamic_cast<PortMalygos*>(ensureCreatureAI(m,players));ai&&!ai->engaged()) {
            LocalRealmPlayer* best=nullptr;float bestD=250.f*250.f;
            for(auto* q:players)if(q&&!q->dead&&q->health&&q->mapId==m.mapId&&q->instanceId==m.instanceId)
                if(const float d=distance2(q->x,q->y,q->z,m.x,m.y,m.z);d<=bestD){best=q;bestD=d;}
            if(best){addThreat(m,best->guid,1);if(!m.targetGuid)m.targetGuid=best->guid;} // AttackStart while he is not attackable
        }
        break;
    }
}
