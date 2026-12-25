// Sunwell Plateau part 3 boss ports (AzerothCore 4e80596, EasternKingdoms/SunwellPlateau): Felmyst's Kalecgos (his
// SmartAI rows) and the Kalecgos encounter - Kalecgos, Sathrovarr the Corruptor and Kalec. Included by local_creature_ai.inc
// (Impl scope). The instance's fire barrier rule (DATA_FELMYST_DOORS, which no boss death sets) is local_instance_ports.inc's
// Sunwell section.

static constexpr uint32_t kLocalSwpKalecgos=24850,kLocalSwpKalec=24891,kLocalSwpSathrovarr=24892;
/// The dragon realm's and the spectral realm's floor (DRAGON_REALM_Z 53.079, DEMON_REALM_Z -74.558): CanAIAttack's 50 yd line.
static constexpr float kLocalSwpRealmLine=50.f;

/// 4.1542 Unit::NearTeleportTo of a character (the realm teleports 46019 / 46020: TARGET_DEST_DB, the character's facing kept).
void swpTeleportPlayer(LocalRealmPlayer& p,float x,float y,float z) {
    if(p.flight.active)return;
    p.x=x;p.y=y;p.z=z;
    p.transportEntry=0;++p.positionRevision;finishLocalTeleport(p,*content);
    if(p.castingSpellId)clearCast(p,LocalCastStatus::Interrupted);
}

/// 4.1542 CanAIAttack(target): the dragon realm's Kalecgos only above the 50 yd line, Sathrovarr only below. The realm has no
/// CanAIAttack hook, so the threat of a unit in the other realm is held aside (its entry at zero, the amount kept) and given
/// back when it returns, and a victim in the other realm is replaced by the best one left (none: no attack this update).
struct SwpRealmFilter {
    std::map<uint64_t,uint64_t> held;
    void apply(LocalCreatureAI& ai,bool upper) {
        auto& m=ai.me();
        auto allowed=[&](uint64_t id){float x,y,z;return !ai.unitPosition(id,x,y,z)||(z>kLocalSwpRealmLine)==upper;};
        for(auto& e:m.threat) {
            if(!e.guid)continue;
            if(!allowed(e.guid)){if(e.amount){held[e.guid]+=e.amount;e.amount=0;}}
            else if(auto it=held.find(e.guid);it!=held.end()){e.amount+=it->second;held.erase(it);}
        }
        if(!m.targetGuid||allowed(m.targetGuid))return;
        uint64_t best=0,amount=0;
        for(const auto& e:m.threat)if(e.guid&&allowed(e.guid)&&(!best||e.amount>amount)){best=e.guid;amount=e.amount;}
        if(best)m.targetGuid=best;else ai.victimValid=false;
    }
};

// ---------------------------------------------------------------- 4.1542 Felmyst's Kalecgos

// port 24844  smart_scripts (Kalecgos 24844)
/// 4.1542 Kalecgos (24844, SmartAI) summoned at Felmyst's death (local_boss_ports_swp2.inc: summoned and sent to point 1).
/// Point 1: his Madrigosa line (1), 4 s later point 2 (1511.65, 550.702, 25.5101). Point 2: Open Brutallus Back Door (46650,
/// spell_felmyst_open_brutallus_back_doors: AfterCast SetBossState(DATA_FELMYST_DOORS, NOT_STARTED) then DONE - the fire
/// barrier 188075's passage rule, see the instance section), 4 s later point 3 (1648.26, 519.377, 165.848). Point 3: despawn.
/// P15 Magisters' Terrace: the same entry is instance_magisters_terrace's Kalecgos (local_instance_ports.inc, ProcessEvent
/// 16547), flying path 248440. The rows of point 6 (row 0: event_param1 0, any motion type - the path's waypoint 6): emote
/// 293, hover off, and 2 s later (timed event 0) Camera Shake - Med 44762 and scale 1 %, 1 s later (timed event 1) Scrying
/// Orb Kill Credit 46307 (KILL_CREDIT2 25042 at TARGET_UNIT_SRC_AREA_ENTRY, 50000 yd; conditions: players only - every
/// living character in the instance), Transform Visual 24085, KalecgosTransform into Kalec 44670 and UPDATE_TEMPLATE 24848
/// (Kalecgos the quest giver of The Scryer's Scryer 11490 / Hard to Kill 11492; Creature::UpdateEntry -> InitEntry sets the
/// new template's native scale). Points 1-3 are POINT_MOTION_TYPE rows (event_param1 8): the waypoint points of that path
/// do not run them.
/// Deviations: 46650 itself is refused (a SpellScript): the port sets the two boss states as its AfterCast does. The visual
/// spells (44762, 24085, 44670's transform aura - the update gives the display) and the hover state are not shown.
struct PortKalecgosFelmyst : LocalCreatureAI {
    enum : uint8_t { kSayMadrigosa=1 };
    static constexpr uint32_t kDataFelmystDoors=3, kScryerQuestBunny=25042, kKalecgosQuestGiver=24848, kEmoteLand=293;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {}
    void justEngagedWith(uint64_t) override {}
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
    void movementInform(uint32_t type,uint32_t point) override {
        if(point==6) { // rows 0-9
            g.npcHandleEmote(me(),kEmoteLand,players());
            scheduler.schedule(2000,[this](LocalTaskContext&){
                me().npcScale=0.01f; // SET_SCALE 1
                scheduler.schedule(1000,[this](LocalTaskContext&){
                    for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId)
                        g.npcKillCredit(*p,kScryerQuestBunny); // 46307
                    updateEntry(kKalecgosQuestGiver);me().npcScale=0; // the native scale again
                });
            });
            return;
        }
        if(type!=kLocalMotionPoint)return;
        if(point==1) {
            talk(kSayMadrigosa);
            scheduler.schedule(4000,[this](LocalTaskContext&){movePoint(2,1511.65f,550.702f,25.5101f);});
        } else if(point==2) {
            setBossState(kDataFelmystDoors,kLocalBossNotStarted); // 46650's AfterCast
            setBossState(kDataFelmystDoors,kLocalBossDone);
            scheduler.schedule(4000,[this](LocalTaskContext&){movePoint(3,1648.26f,519.377f,165.848f);});
        } else if(point==3)despawnOrUnsummon(me());
    }
};

// ---------------------------------------------------------------- 4.1542 Kalecgos, Sathrovarr, Kalec

// port 24850 boss_kalecgos EasternKingdoms/SunwellPlateau/boss_kalecgos.cpp
/// 4.1542 boss_kalecgos (BossAI, DATA_KALECGOS; invincible; CanAIAttack above the 50 yd line, SwpRealmFilter; CheckInRoom
/// 50 yd from home). Reset: full health, aggressive and attackable again, ClearPlayerAuras (the curses, the spectral realm), the
/// health checks 10 % (Sathrovarr's ACTION_ENRAGE_OTHER, his own ACTION_ENRAGE) and 1 % (ACTION_BANISH). Engaged: his aggro
/// line; Arcane Buffet (45018) at 8 s every 8 s; Frost Breath (44799) at the victim at 15 s every 15 s; Wild Magic (one of
/// 44978 45001 45002 45004 45006 45010 with SPELLVALUE_MAX_TARGETS 1: one enemy within 100 yd) at 6 s every 6-7 s; Tail Lash
/// (45122) at the victim at 25 s every 15 s; Spectral Blast (44869) at 13 s every 20-30 s; at 9 s Kalec (24891 at 1702.21,
/// 931.7, -74.56) and Sathrovarr (24892 at 1704.62, 927.78, -73.9) in the spectral realm. Slay line. DoAction: ENRAGE /
/// ENRAGE_OTHER - his line (5 / 4) and Crazed Rage (44807); BANISH - Banish (44836), the scheduler cleared; SATH_BANISH; once
/// he is banished and Sathrovarr too: 1 s passive, auras gone, not attackable, friendly; 2 s Sathrovarr killed; 10 s his win
/// line; 20 s invisible, dead (DONE) - the player auras cleared and Sathrovarr's, Sathrovarr passive and moved up to
/// (1696.20, 915.0, 53.079). KALEC_DIED: 1 s passive, auras gone, not attackable, his line 3; 9 s evade; player auras cleared.
/// Spectral Blast (spell_kalecgos_spectral_blast_dummy): one random enemy above the line, without Spectral Exhaustion (44867),
/// not his victim, gets the Spectral Rift (44866: object 187055 for 15 s) and the teleport (46019) into the spectral realm
/// with Spectral Realm (46021, 60 s). The realm's end (spell_kalecgos_spectral_realm_aura: the aura's removal - expiry, death,
/// ClearPlayerAuras): Spectral Exhaustion (60 s) and the teleport back (46020, 1704.34, 928.17, 53.079). The rift
/// (spell_kalecgos_spectral_realm_dummy): an enemy without the exhaustion enters the realm the same way.
/// Deviations: 44869, 44866, 46648 (the blast's visual), 46019, 46020 and 46021 are refused (SpellScripts, unsupported
/// effects): the blast's target, its rift and the realm are the port's (the realm's holders and their 60 s kept here, the
/// teleports the port's); the rift is a summoned object for its 15 s, entered by standing within 3 yd of it above the line (no
/// object use); 44866's 5700 to the holder's enemies and its knock-back are not carried; Wild Magic's 45004 (unsupported effect)
/// is rolled and not cast; Wild Magic is its aura given straight to the chosen enemy (addAura: the cast would reach the whole
/// area); Sathrovarr's NearTeleportTo up to the dragon realm before his death (the
/// realm has no creature teleport), the sleeping stand state, the lift-off emote, disable-gravity and SetRegeneratingHealth(false) are not carried.
struct PortKalecgos : LocalBossAI {
    enum : uint32_t { kArcaneBuffet=45018, kFrostBreath=44799, kTailLash=45122, kCrazedRage=44807, kBanish=44836,
                      kSpectralExhaustion=44867, kSpectralRift=187055, kWildMagicRefused=45004 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayWin=2, kSayEnrageEvil=3, kSaySathEnrageMe=4, kSayKalecEnrageSath=5 };
    enum : int32_t { kActionEnrage=1, kActionBanish=2, kActionSathBanish=3, kActionKalecDied=4, kActionEnrageOther=5 };
    static constexpr int32_t kActionSathClearCurses=100; // Sathrovarr's port: the curses gone (ClearPlayerAuras)
    static constexpr float kSpectralX=1704.34f,kSpectralY=928.17f,kSpectralZ=-74.558f,kNormalZ=53.079f;
    static constexpr uint32_t kRealmMs=60000,kRiftMs=15000;
    struct RealmHolder { uint64_t player; uint32_t remainingMs; };
    struct Rift { float x,y,z; uint32_t remainingMs; };
    std::vector<RealmHolder> realm;
    std::vector<Rift> rifts;
    SwpRealmFilter filter;
    LocalTaskScheduler timed; // me->m_Events
    bool sathBanished=false,banished=false,ending=false;
    using LocalBossAI::LocalBossAI;
    LocalRealmNpc* sathrovarr(){return g.swpInstanceCreature(me(),kLocalSwpSathrovarr,true);}
    void reset() override {
        LocalBossAI::reset();
        me().health=me().maxHealth;
        setReactState(2);
        setUnitFlag(kLocalUnitFlagNonAttackable,false);setUnitFlag(kLocalUnitFlagNotSelectable,false);
        invincible=true;sathBanished=false;banished=false;ending=false;
        clearPlayerAuras();
        healthChecks.clear();
        scheduleHealthCheck({10},[this]{
            if(auto* s=sathrovarr())doActionOf(*s,kActionEnrageOther);
            doAction(kActionEnrage);
        });
        scheduleHealthCheck({1},[this]{doAction(kActionBanish);});
    }
    /// ClearPlayerAuras: the curses (Sathrovarr's port) and the spectral realm (its removal: exhaustion, back up).
    void clearPlayerAuras() {
        if(auto* s=sathrovarr())doActionOf(*s,kActionSathClearCurses);
        const auto holders=realm;realm.clear();
        for(const auto& h:holders)leaveRealm(h.player);
        rifts.clear();
    }
    bool inRealm(uint64_t player) const {return std::any_of(realm.begin(),realm.end(),[&](const auto& h){return h.player==player;});}
    void enterRealm(LocalRealmPlayer& p) {
        if(inRealm(p.guid))return;
        g.swpTeleportPlayer(p,kSpectralX,kSpectralY,kSpectralZ); // 46019
        realm.push_back({p.guid,kRealmMs});                    // 46021
    }
    /// spell_kalecgos_spectral_realm_aura::OnRemove: Spectral Exhaustion, then the teleport back (46020).
    void leaveRealm(uint64_t player) {
        auto* p=playerUnit(player);
        if(!p||p->mapId!=me().mapId||p->instanceId!=me().instanceId)return;
        addAura(kSpectralExhaustion,p->guid);
        g.swpTeleportPlayer(*p,kSpectralX,kSpectralY,kNormalZ);
    }
    bool blastCandidate(const LocalRealmPlayer* p) {
        return p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&g.npcCanAttack(*p,me())&&
               p->z>=kLocalSwpRealmLine&&!unitHasAura(p->guid,kSpectralExhaustion)&&p->guid!=victim()&&!inRealm(p->guid)&&
               distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=100.f*100.f;
    }
    /// spell_kalecgos_spectral_blast_dummy (FilterTargets: SpectralBlastCheck, RandomResize 1; HandleDummy).
    void spectralBlast() {
        std::vector<LocalRealmPlayer*> list;
        for(auto* p:players())if(blastCandidate(p))list.push_back(p);
        if(list.empty())return;
        auto* p=list[urand(0,uint32_t(list.size()-1))];
        summonGameObject(kSpectralRift,p->x,p->y,p->z,p->orientation,kRiftMs); // 44866
        rifts.push_back({p->x,p->y,p->z,kRiftMs});
        enterRealm(*p);
    }
    void tickRealm(uint32_t diff) {
        for(auto it=realm.begin();it!=realm.end();) {
            auto* p=playerUnit(it->player);
            const bool gone=!p||p->mapId!=me().mapId||p->instanceId!=me().instanceId;
            if(!gone&&!p->dead&&it->remainingMs>diff){it->remainingMs-=diff;++it;continue;}
            const uint64_t id=it->player;it=realm.erase(it);
            if(!gone)leaveRealm(id);
        }
        for(auto it=rifts.begin();it!=rifts.end();) {
            if(it->remainingMs<=diff){it=rifts.erase(it);continue;}
            it->remainingMs-=diff;
            for(auto* p:players())if(blastCandidate(p)&&distance2(p->x,p->y,p->z,it->x,it->y,it->z)<=3.f*3.f)enterRealm(*p);
            ++it;
        }
    }
    void preUpdate(uint32_t diff) override {
        LocalBossAI::preUpdate(diff);
        filter.apply(*this,true);
    }
    void updateAI(uint32_t diff) override {
        timed.update(diff);
        tickRealm(diff);
        if(me().dead)return;
        if(engaged()&&distance2(me().x,me().y,me().z,me().homeX,me().homeY,me().homeZ)>50.f*50.f){enterEvadeModeOf(me());return;} // CheckInRoom
        LocalBossAI::updateAI(diff);
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        scheduleTimedEvent(8000,8000,[this]{doCastAOE(kArcaneBuffet);},8000);
        scheduleTimedEvent(15000,15000,[this]{doCastVictim(kFrostBreath);},15000);
        scheduleTimedEvent(6000,6000,[this]{
            static constexpr uint32_t kWildMagic[6]={44978,45001,45002,kWildMagicRefused,45006,45010};
            const uint32_t spell=kWildMagic[urand(0,5)];
            if(spell==kWildMagicRefused)return;
            if(const uint64_t t=selectTarget(Select::Random,0,100.f,false))addAura(spell,t);
        },6000,7000);
        scheduleTimedEvent(25000,25000,[this]{doCastVictim(kTailLash);},15000);
        scheduleTimedEvent(13000,13000,[this]{spectralBlast();},20000,30000);
        scheduler.schedule(9000,[this](LocalTaskContext&){
            auto* kalec=summon(kLocalSwpKalec,1702.21f,931.7f,-74.56f,5.07f,kLocalSummonManual,0);
            const uint64_t kalecId=kalec?kalec->guid:0;
            auto* sath=summon(kLocalSwpSathrovarr,1704.62f,927.78f,-73.9f,2.0f,kLocalSummonManual,0);
            const uint64_t sathId=sath?sath->guid:0;
            // Kalec and Sathrovarr fight each other (their factions, MoveInLineOfSight in the reference).
            if(auto* k=creatureUnit(kalecId);k&&sathId)attackStart(*k,sathId);
            if(auto* s=creatureUnit(sathId);s&&kalecId)attackStart(*s,kalecId);
        });
        talk(kSayAggro);
    }
    void killedUnit(uint64_t victim_) override {talk(kSaySlay,victim_);}
    void doAction(int32_t action) override {
        if(action==kActionEnrage||action==kActionEnrageOther) {
            talk(action==kActionEnrage?kSayKalecEnrageSath:kSaySathEnrageMe);
            doCastSelf(kCrazedRage,true);
            return;
        } else if(action==kActionBanish) {
            doCastSelf(kBanish,true);banished=true;
            scheduler.cancelAll();
        } else if(action==kActionSathBanish) {
            sathBanished=true;
        } else if(action==kActionKalecDied) {
            scheduler.cancelAll();
            timed.schedule(1000,[this](LocalTaskContext&){
                    setReactState(0);removeAllAuras();setUnitFlag(kLocalUnitFlagNonAttackable,true);talk(kSayEnrageEvil);})
                 .schedule(9000,[this](LocalTaskContext&){enterEvadeModeOf(me());});
            clearPlayerAuras();
            return;
        }
        if(banished&&sathBanished&&!ending) {
            ending=true;
            scheduler.cancelAll();
            timed.schedule(1000,[this](LocalTaskContext&){
                    removeAllAuras();setReactState(0);setUnitFlag(kLocalUnitFlagNonAttackable,true);setFaction(35);}) // FACTION_FRIENDLY
                 .schedule(2000,[this](LocalTaskContext&){
                    if(auto* s=sathrovarr()){std::erase(summons,s->guid);g.npcKillSelf(*s,players());}}) // Unit::Kill(me, Sath)
                 .schedule(10000,[this](LocalTaskContext&){talk(kSayWin);})
                 .schedule(20000,[this](LocalTaskContext&){setVisible(false);g.npcKillSelf(me(),players());});
            clearPlayerAuras();
            if(auto* s=sathrovarr()) {
                g.npcClearBuffs(*s);s->npcReactState=0;g.npcMoveIdle(*s); // RemoveAllAuras, REACT_PASSIVE, MovementExpired
            }
        }
    }
    void justDied(uint64_t killer) override {
        LocalBossAI::justDied(killer);
        const auto holders=realm;realm.clear();rifts.clear();
        for(const auto& h:holders)leaveRealm(h.player);
    }
};

// port 24892 boss_sathrovarr EasternKingdoms/SunwellPlateau/boss_kalecgos.cpp
/// 4.1542 boss_sathrovarr (ScriptedAI; invincible; CanAIAttack below the 50 yd line, SwpRealmFilter). Reset: Demonic Visual
/// (44800) and Spectral Invisibility (44801). Engaged: his aggro line; Shadow Bolt (45031) at the victim at 7 s every 9 s (20 %:
/// his spell line 3); Curse of Boundless Agony (45032 with SPELLVALUE_MAX_TARGETS 1) at 40 s every 40 s; Corruption Strike
/// (45029) at the victim at 20 s every 9 s (20 %: his line 4); every 1 s until below 10 %: Kalecgos's ACTION_ENRAGE_OTHER and
/// his own Crazed Rage (44807); every 1 s until below 1 %: Kalecgos's ACTION_SATH_BANISH and his Banish (44836). Slay line on a
/// character. Death: Curse of Boundless Agony Remove (45050: every curse gone) and his death line. The curse
/// (spell_kalecgos_curse_of_boundless_agony_aura): 100 shadow each second for 30 s, doubled at ticks 6, 11, 16, 21 and 26; its
/// removal while the encounter is in progress casts 45034 (one ally of the holder within 100 yd: the curse moves on).
/// Deviations: 45032, 45034 and 45050 are refused (an AuraScript; unsupported) - the curse is the port's: one random character
/// within 100 yd of him (Kalec, also an enemy of his area, is not chosen), its ticks the port's aura damage, its move to one
/// other character within 100 yd of the holder at the 30 s end while Kalecgos's encounter is IN_PROGRESS, and it cannot be
/// dispelled; the curse's visual casts (45083 45084 45085) are not carried; Spectral Invisibility (44801, refused) is not cast:
/// he is visible from the dragon realm.
struct PortSathrovarr : LocalCreatureAI {
    enum : uint32_t { kShadowBolt=45031, kCorruptionStrike=45029, kCrazedRage=44807, kBanish=44836, kDemonicVisual=44800,
                      kCurse=45032 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayDeath=2, kSaySpell1=3, kSaySpell2=4 };
    enum : int32_t { kActionEnrage=1, kActionBanish=2, kActionSathBanish=3, kActionEnrageOther=5, kActionClearCurses=100 };
    static constexpr uint32_t kDataKalecgos=0;
    struct Curse { uint64_t player; uint32_t tick,nextMs,amount; };
    std::vector<Curse> curses;
    SwpRealmFilter filter;
    using LocalCreatureAI::LocalCreatureAI;
    LocalRealmNpc* kalecgos(){return g.swpInstanceCreature(me(),kLocalSwpKalecgos,true);}
    void reset() override {
        invincible=true;
        doCastSelf(kDemonicVisual,true);
    }
    void preUpdate(uint32_t) override {filter.apply(*this,false);}
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        scheduleTimedEvent(7000,7000,[this]{if(urand(1,100)<=20)talk(kSaySpell1);doCastVictim(kShadowBolt);},9000);
        scheduleTimedEvent(40000,40000,[this]{
            float x=me().x,y=me().y,z=me().z;
            if(auto* p=randomPlayerNear(x,y,z,0))curse(p->guid);
        },40000);
        scheduleTimedEvent(20000,20000,[this]{if(urand(1,100)<=20)talk(kSaySpell2);doCastVictim(kCorruptionStrike);},9000);
        scheduler.schedule(1000,[this](LocalTaskContext& c){
            if(!healthBelowPct(10)){c.repeat();return;}
            if(auto* k=kalecgos())doActionOf(*k,kActionEnrageOther);
            doAction(kActionEnrage);
        });
        scheduler.schedule(1000,[this](LocalTaskContext& c){
            if(!healthBelowPct(1)){c.repeat();return;}
            if(auto* k=kalecgos())doActionOf(*k,kActionSathBanish);
            doAction(kActionBanish);
        });
    }
    LocalRealmPlayer* randomPlayerNear(float x,float y,float z,uint64_t except) {
        std::vector<LocalRealmPlayer*> list;
        for(auto* p:players())
            if(p&&!p->dead&&p->health&&p->guid!=except&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&
               distance2(p->x,p->y,p->z,x,y,z)<=100.f*100.f)list.push_back(p);
        return list.empty()?nullptr:list[urand(0,uint32_t(list.size()-1))];
    }
    void curse(uint64_t player) {
        if(std::any_of(curses.begin(),curses.end(),[&](const auto& c){return c.player==player;}))return;
        curses.push_back({player,0,1000,100});
    }
    void tickCurses(uint32_t diff) {
        std::vector<uint64_t> ended;
        for(auto it=curses.begin();it!=curses.end();) {
            auto* p=playerUnit(it->player);
            if(!p||p->dead||p->mapId!=me().mapId||p->instanceId!=me().instanceId){it=curses.erase(it);continue;}
            if(it->nextMs>diff){it->nextMs-=diff;++it;continue;}
            it->nextMs+=1000-diff;
            ++it->tick;
            if(it->tick>1&&it->tick%5==1)it->amount*=2; // OnPeriodic
            g.npcAuraDamage(me(),*p,kCurse,32,it->amount,players(),false);
            if(it->tick>=30){ended.push_back(it->player);it=curses.erase(it);continue;}
            ++it;
        }
        // OnRemove: CastCustomSpell(45034, MAX_TARGETS 1) at the holder's allies within 100 yd while the encounter runs.
        for(const auto id:ended) {
            if(bossState(kDataKalecgos)!=kLocalBossInProgress)continue;
            auto* p=playerUnit(id);if(!p)continue;
            if(auto* next=randomPlayerNear(p->x,p->y,p->z,id))curse(next->guid);
        }
    }
    void updateAI(uint32_t diff) override {
        tickCurses(diff);
        if(!updateVictim())return;
        scheduler.update(diff);
        doMeleeAttackIfReady();
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSaySlay);}
    void justDied(uint64_t) override {
        curses.clear(); // 45050
        talk(kSayDeath);
    }
    void doAction(int32_t action) override {
        if(action==kActionEnrage||action==kActionEnrageOther)doCastSelf(kCrazedRage,true);
        else if(action==kActionBanish)doCastSelf(kBanish,true);
        else if(action==kActionClearCurses)curses.clear();
    }
};

// port 24891 boss_kalec EasternKingdoms/SunwellPlateau/boss_kalecgos.cpp
/// 4.1542 boss_kalec (ScriptedAI), the human Kalecgos in the spectral realm. Engaged: his aggro line; Revitalize (45027) at 5 s
/// every 10 s; Heroic Strike (45026) at the victim at 3 s every 5 s; his near-death lines once below 50 % and below 10 %
/// (checked each second). Death: Kalecgos's ACTION_KALEC_DIED.
/// Deviations: Revitalize (45027: the party's periodic heal and energize, an unsupported effect) and Kalecgos's Spectral
/// Invisibility on him (44801) are refused and not cast.
struct PortKalec : LocalCreatureAI {
    enum : uint32_t { kHeroicStrike=45026 };
    enum : uint8_t { kSayAggro=0, kSayNearDeath=1, kSayNearDeath2=2 };
    static constexpr int32_t kActionKalecDied=4;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {}
    void justEngagedWith(uint64_t) override {
        scheduleTimedEvent(3000,3000,[this]{doCastVictim(kHeroicStrike);},5000);
        scheduler.schedule(1000,[this](LocalTaskContext& c){if(healthBelowPct(50))talk(kSayNearDeath);else c.repeat();});
        scheduler.schedule(1000,[this](LocalTaskContext& c){if(healthBelowPct(10))talk(kSayNearDeath2);else c.repeat();});
        talk(kSayAggro);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        doMeleeAttackIfReady();
    }
    void justDied(uint64_t) override {
        if(auto* k=g.swpInstanceCreature(me(),kLocalSwpKalecgos,true))doActionOf(*k,kActionKalecDied);
    }
};
