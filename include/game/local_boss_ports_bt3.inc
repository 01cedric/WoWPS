// Black Temple part 3 boss ports (AzerothCore 4e80596 scripts): the Reliquary of Souls with the Essences of Suffering,
// Desire and Anger, and the Illidari Council with Gathios, Zerevor, Malande and Veras. Included by local_creature_ai.inc (Impl
// scope). The instance's doors and boss states come from the generated instance tables (instance_black_temple).

static constexpr uint32_t kLocalReliquaryOfTheLost=22856,kLocalEssenceOfSuffering=23418,kLocalEssenceOfDesire=23419,
    kLocalEssenceOfAnger=23420,kLocalEnslavedSoul=23469;
static constexpr uint32_t kLocalIllidariCouncil=23426,kLocalGathios=22949,kLocalZerevor=22950,kLocalMalande=22951,kLocalVeras=22952;

/// 4.1535 the living characters of the creature's map instance within a radius (the area spells' enemy selection).
std::vector<LocalRealmPlayer*> bt3PlayersNear(const LocalRealmNpc& around,float radius,const std::vector<LocalRealmPlayer*>& players) {
    std::vector<LocalRealmPlayer*> out;
    for(auto* p:players)if(p&&!p->dead&&p->health&&p->mapId==around.mapId&&p->instanceId==around.instanceId&&
                             distance2(p->x,p->y,p->z,around.x,around.y,around.z)<=radius*radius)out.push_back(p);
    return out;
}
LocalRealmNpc* bt3Creature(uint32_t mapId,uint32_t instanceId,uint32_t entry) {
    for(auto& m:npcs)if(m.entry==entry&&m.mapId==mapId&&m.instanceId==instanceId&&!m.npcUnsummoned&&!m.npcDespawned)return &m;
    return nullptr;
}

// ---------------------------------------------------------------- 4.1535 Black Temple: Reliquary of Souls

// port 22856 boss_reliquary_of_souls Outland/BlackTemple/boss_reliquary_of_souls.cpp
/// 4.1535 boss_reliquary_of_souls (BossAI, DATA_RELIQUARY_OF_SOULS). Reset: asleep. A character within 90 yd (2D), in front
/// (a quarter circle) and in line of sight wakes it: in combat with the zone, standing, and 5 s later it submerges and summons
/// the Essence of Suffering. An essence summon turns passive and 4 s later every summon gets ACTION_ENGAGE_ESSENCE. An essence
/// returning (DoAction 1 / 2): it stands, 8 s later two Enslaved Souls and then sixteen more one every 1.2 s, and 38 s after
/// the return the summons go and the next essence (Desire, then Anger) is summoned. It never attacks or moves; it evades when
/// no character is within 80 yd. The Essence of Anger's death kills it.
/// Deviations: Summon Enslaved Soul (41537: a force cast of 41538 - Summon 23469 - at the area entry targets its conditions
/// pick) is refused - the port summons each Enslaved Soul itself at a random point 10-25 yd around it (corpse 10 s after
/// death), in combat with the zone; the essence summon spells (41488 / 41493 / 41496) are the port's own summons at its spot,
/// so the summon handling runs for each; the stand states (sleep / submerged) and the emerge visual 50142 are not shown.
struct PortReliquaryOfSouls : LocalBossAI {
    enum : int32_t { kActionSuffering=1, kActionDesire=2, kActionAnger=3, kActionEngage=4 };
    bool asleep=true;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        despawnSummons();
        asleep=true;
        setCombatMovement(false);
        LocalBossAI::reset();
    }
    void summonEssence(uint32_t entry_) {
        summon(entry_,me().x,me().y,me().z,me().orientation,kLocalSummonManual,0);
    }
    void moveInLineOfSight(uint64_t who) override {
        if(!asleep)return;
        auto* p=playerUnit(who);
        if(!p||p->dead||!p->health)return;
        const float dx=p->x-me().x,dy=p->y-me().y;
        if(dx*dx+dy*dy>90.f*90.f||!withinLOS(who))return;
        float diff=std::atan2(dy,dx)-me().orientation; // Unit::isInFront(who, M_PI / 4)
        while(diff>3.14159265f)diff-=6.2831853f;
        while(diff<-3.14159265f)diff+=6.2831853f;
        if(std::fabs(diff)>3.14159265f/8.f)return;
        asleep=false;
        setInCombatWithZone();
        scheduler.schedule(5000,[this](LocalTaskContext&){summonEssence(kLocalEssenceOfSuffering);});
    }
    void phaseTransitionSpawns() {
        scheduler.schedule(8000,[this](LocalTaskContext&){
            spawnSoul();spawnSoul();
            for(uint32_t i=0;i<16;++i)scheduler.schedule(i*1200u+1u,[this](LocalTaskContext&){spawnSoul();});
        });
    }
    void spawnSoul() {
        const float a=float(urand(0,6283))/1000.f,r=10.f+float(urand(0,1500))/100.f;
        if(auto* s=summon(kLocalEnslavedSoul,me().x+r*std::cos(a),me().y+r*std::sin(a),me().z,a,kLocalSummonCorpseTimed,10000))doZoneInCombat(s);
    }
    void doAction(int32_t param) override {
        if(param==kActionSuffering||param==kActionDesire) {
            phaseTransitionSpawns();
            const uint32_t next=param==kActionSuffering?kLocalEssenceOfDesire:kLocalEssenceOfAnger;
            scheduler.schedule(38000,[this,next](LocalTaskContext&){despawnSummons();summonEssence(next);});
        }
    }
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        if(s.entry==kLocalEnslavedSoul)return;
        s.npcReactState=0; // REACT_PASSIVE
        g.npcSetUnitFlags(s,kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,true);
        scheduler.schedule(4000,[this](LocalTaskContext&){
            for(const uint64_t id:summons)if(auto* m=creatureUnit(id);m&&!m->dead)if(auto* ai=g.bindAI(*m,players()))ai->doAction(kActionEngage);
        });
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {std::erase(summons,s.guid);if(s.npcSummonType&&!s.npcUnsummoned)g.npcUnsummon(s,players());}
    void justDied(uint64_t killer) override {summons.clear();LocalBossAI::justDied(killer);}
    void updateAI(uint32_t diff) override {
        if(asleep)return;
        scheduler.update(diff);
        if(engaged()&&g.bt3PlayersNear(me(),80.f,players()).empty()){enterEvadeMode();return;} // CheckEvadeIfOutOfCombatArea
        updateVictim();
    }
};

/// 4.1535 the shared part of the three essences (ScriptedAI): ACTION_ENGAGE_ESSENCE makes the essence selectable, aggressive and
/// in combat with the zone; a killing blow leaves it at 1 health, non-attackable and passive with its recap line, and it walks
/// home (POINT_GO_BACK): 1.5 s after arriving the Reliquary gets its action and the essence goes 0.2 s later (SuckBackEvent).
struct PortReliquaryEssence : LocalCreatureAI {
    int32_t returnAction=0;
    uint8_t recapLine=0,slayLine=0;
    bool returning=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {scheduler.cancelAll();}
    void doAction(int32_t param) override {
        if(param!=PortReliquaryOfSouls::kActionEngage)return;
        setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,false);
        setReactState(2); // REACT_AGGRESSIVE
        setInCombatWithZone();
    }
    virtual void beginReturn(){}
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(!returnAction||damage<me().health)return;
        damage=me().health?me().health-1:0;
        if(returning)return;
        returning=true;
        beginReturn();
        setUnitFlag(kLocalUnitFlagNonAttackable,true);
        talk(recapLine);
        setReactState(0);
        stopMoving();
        scheduler.cancelAll();
        movePoint(1,me().homeX,me().homeY,me().homeZ);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=1)return;
        setFacing(3.14159265f/2.f);
        scheduler.schedule(1500,[this](LocalTaskContext&){
            if(auto* rel=creatureUnit(me().npcSummoner))if(auto* ai=g.bindAI(*rel,players()))ai->doAction(returnAction);
            scheduler.schedule(200,[this](LocalTaskContext&){despawnOrUnsummon(me());});
        });
    }
    void killedUnit(uint64_t) override {talk(slayLine);}
    void updateAI(uint32_t diff) override {
        if(returning){scheduler.update(diff);return;}
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// port 23418 boss_essence_of_suffering Outland/BlackTemple/boss_reliquary_of_souls.cpp
/// 4.1535 boss_essence_of_suffering. Engaged: its freed line; Frenzy with its enrage line and emote every 45 s from 45 s (the
/// emote again 3 s later); Soul Drain every 30 s from 25 s. Recap: the passive aura goes, so the fixate stops.
/// Deviations: Aura of Suffering (41292, spell_reliquary_of_souls_aura_of_suffering_aura) is refused - the port gives every
/// character within 28 yd its trigger 42017 (-100 % armor, -400 defense) while it stands there and takes it back when the
/// character leaves or the essence goes; the aura's -100 % healing taken and no health regeneration (MOD_HEALING_PCT /
/// MOD_REGEN) are not carried. Essence of Suffering Passive (41296: every 5 s the fixate 41294, spell_reliquary_of_souls_fixate
/// - the nearest enemy within 28 yd is fixated by 41295 for 10 s) is the port's fixate on the nearest character; the passive's
/// -100 % weapon crit (41296 EFFECT_0) and 41623 are not carried. Soul Drain's MaxAffectedTargets 3 is not carried.
struct PortEssenceOfSuffering : PortReliquaryEssence {
    enum : uint32_t { kSufferingTrigger=42017, kFrenzy=41305, kSoulDrain=41303 };
    enum : uint8_t { kSayFreed=0, kSayAggro=1, kSaySlay=2, kSayRecap=3, kSayAfter=4, kSayEnrage=5, kEmoteEnrage=6 };
    std::vector<uint64_t> suffering;
    bool passive=false;
    PortEssenceOfSuffering(Impl& o,const LocalRealmNpc& n):PortReliquaryEssence(o,n){returnAction=PortReliquaryOfSouls::kActionSuffering;recapLine=kSayRecap;slayLine=kSaySlay;}
    void clearSuffering(){for(const uint64_t p:suffering)removeAuraFromPlayer(p,kSufferingTrigger);suffering.clear();}
    void beginReturn() override {passive=false;clearSuffering();}
    void reset() override {PortReliquaryEssence::reset();clearSuffering();passive=false;}
    void justEngagedWith(uint64_t) override {
        talk(kSayFreed);
        passive=true;
        scheduleTimedEvent(1000,1000,[this]{ // the area aura's update
            const auto near=g.bt3PlayersNear(me(),28.f,players());
            for(auto it=suffering.begin();it!=suffering.end();) {
                if(std::none_of(near.begin(),near.end(),[&](auto* p){return p->guid==*it;})){removeAuraFromPlayer(*it,kSufferingTrigger);it=suffering.erase(it);}
                else ++it;
            }
            for(auto* p:near)if(std::find(suffering.begin(),suffering.end(),p->guid)==suffering.end()){addAura(kSufferingTrigger,p->guid);suffering.push_back(p->guid);}
        },1000);
        scheduleTimedEvent(5000,5000,[this]{ // 41296's periodic fixate 41294 / 41295
            if(!passive)return;
            LocalRealmPlayer* best=nullptr;float bd=28.f*28.f;
            for(auto* p:g.bt3PlayersNear(me(),28.f,players())){const float d=distance2(p->x,p->y,p->z,me().x,me().y,me().z);if(d<=bd){bd=d;best=p;}}
            if(best){me().fixateGuid=best->guid;me().fixateMs=10000;}
        },5000);
        scheduleTimedEvent(45000,45000,[this]{
            talk(kSayEnrage);talk(kEmoteEnrage);
            doCastSelf(kFrenzy);
            scheduler.schedule(3000,[this](LocalTaskContext&){talk(kEmoteEnrage);});
        },45000);
        scheduleTimedEvent(25000,25000,[this]{doCastSelf(kSoulDrain);},30000);
    }
    void justDied(uint64_t) override {clearSuffering();}
};

// port 23419 boss_essence_of_desire Outland/BlackTemple/boss_reliquary_of_souls.cpp
/// 4.1535 boss_essence_of_desire. Engaged: its freed line; Deaden at its victim every 31 s from 28 s (its special line at 50 %);
/// Spirit Shock at its victim from 8-12 s, again 1.2 s after a cast that went out, otherwise 3-8 s later; Rune Shield every 15 s
/// from 13 s.
/// Deviations: Aura of Desire (41350, spell_reliquary_of_souls_aura_of_desire_aura) is refused - its proc (a character's damage
/// to the essence makes the essence cast 41352 at that character for half the damage) is the port's: half of each character's
/// damage comes back as 41352's shadow damage; the aura's +100 % healing taken and its -5 % maximum mana per 8 s tick (up to
/// -100 %) are not carried (the realm has no maximum-mana aura on characters).
struct PortEssenceOfDesire : PortReliquaryEssence {
    enum : uint32_t { kDesireDamage=41352, kDeaden=41410, kSpiritShock=41426, kRuneShield=41431 };
    enum : uint8_t { kSayFreed=0, kSaySlay=1, kSaySpec=2, kSayRecap=3, kSayAfter=4 };
    PortEssenceOfDesire(Impl& o,const LocalRealmNpc& n):PortReliquaryEssence(o,n){returnAction=PortReliquaryOfSouls::kActionDesire;recapLine=kSayRecap;slayLine=kSaySlay;}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(auto* p=playerUnit(attacker);p&&damage>=2&&!returning)g.npcAuraDamage(me(),*p,kDesireDamage,32,damage/2,players(),false);
        PortReliquaryEssence::damageTaken(attacker,damage);
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayFreed);
        scheduleTimedEvent(28000,28000,[this]{if(urand(0,99)<50)talk(kSaySpec);doCastVictim(kDeaden);},31000);
        scheduler.schedule(8000+urand(0,4000),[this](LocalTaskContext& c){
            if(casting()){c.repeat(1200);return;}
            if(doCastVictim(kSpiritShock))c.repeat(1200);
            else c.repeat(3000+urand(0,5000));
        });
        scheduleTimedEvent(13000,13000,[this]{doCastSelf(kRuneShield);},15000);
    }
};

// port 23420 boss_essence_of_anger Outland/BlackTemple/boss_reliquary_of_souls.cpp
/// 4.1535 boss_essence_of_anger. Engaged: its freed line; Spite every 25 s from 15 s (its special line at 30 %); Soul Scream at
/// its victim every 10 s; every second, a new victim since the last check makes it cast Seethe. Death: its death line and the
/// Reliquary dies (Unit::Kill).
/// Deviations: Aura of Anger (41337, spell_reliquary_of_souls_aura_of_anger_aura) is refused - the port deals its periodic
/// shadow damage itself: every 3 s each character within 28 yd takes 100 times the number of ticks it has stood in the aura
/// (the count restarts when it leaves); the +5 % damage done per tick on characters is not carried. Spite (41376 with
/// MaxAffectedTargets 3, spell_reliquary_of_souls_spite_aura) is refused - the port marks up to three random characters within
/// 12 yd and 6 s later deals Spite's 7444 nature damage (41377) to each; Spite's and 41377's damage immunity are not carried.
/// Seethe 41364 is admitted without its EFFECT_2 (the force cast of 41520: +200 % threat of the enemies around it; a row edit
/// in npc_spell_scripts.py), so its melee haste and size are kept.
struct PortEssenceOfAnger : PortReliquaryEssence {
    enum : uint32_t { kAuraOfAnger=41337, kSpiteDamage=41377, kSoulScream=41545, kSeethe=41364 };
    enum : uint8_t { kSayFreed=0, kSaySlay=1, kSaySpec=2, kSayRecap=3, kSayDeath=4 };
    std::unordered_map<uint64_t,uint32_t> angerTicks;
    std::vector<std::pair<uint64_t,uint32_t>> spites;
    uint64_t lastVictim=0;
    PortEssenceOfAnger(Impl& o,const LocalRealmNpc& n):PortReliquaryEssence(o,n){returnAction=0;slayLine=kSaySlay;}
    void reset() override {PortReliquaryEssence::reset();angerTicks.clear();spites.clear();lastVictim=0;}
    void justEngagedWith(uint64_t) override {
        talk(kSayFreed);
        scheduleTimedEvent(3000,3000,[this]{ // 41337's PERIODIC_DAMAGE, 3000 ms, amount x tick number
            const auto near=g.bt3PlayersNear(me(),28.f,players());
            std::erase_if(angerTicks,[&](const auto& e){return std::none_of(near.begin(),near.end(),[&](auto* p){return p->guid==e.first;});});
            for(auto* p:near){auto& t=angerTicks[p->guid];++t;g.npcAuraDamage(me(),*p,kAuraOfAnger,32,100u*t,players(),false);}
        },3000);
        scheduleTimedEvent(15000,15000,[this]{
            if(urand(0,99)<30)talk(kSaySpec);
            auto list=g.bt3PlayersNear(me(),12.f,players());
            for(uint32_t n=0;n<3&&!list.empty();++n) {
                const size_t k=urand(0,uint32_t(list.size()-1));
                spites.push_back({list[k]->guid,6000});
                list.erase(list.begin()+long(k));
            }
        },25000);
        scheduleTimedEvent(10000,10000,[this]{doCastVictim(kSoulScream);},10000);
        scheduleTimedEvent(1000,1000,[this]{
            if(const uint64_t v=victim()){if(lastVictim&&lastVictim!=v)doCastSelf(kSeethe);lastVictim=v;}
        },1000);
    }
    void updateAI(uint32_t diff) override {
        for(auto it=spites.begin();it!=spites.end();) {
            if(it->second>diff){it->second-=diff;++it;continue;}
            if(auto* p=playerUnit(it->first);p&&!p->dead&&p->health)g.npcAuraDamage(me(),*p,kSpiteDamage,8,7444,players(),false);
            it=spites.erase(it);
        }
        PortReliquaryEssence::updateAI(diff);
    }
    void justDied(uint64_t) override {
        talk(kSayDeath);
        if(auto* rel=creatureUnit(me().npcSummoner);rel&&!rel->dead)g.killNpcByNpc(*rel,*rel,players());
    }
};

// ---------------------------------------------------------------- 4.1535 Black Temple: the Illidari Council

// port 23426 boss_illidari_council Outland/BlackTemple/boss_illidari_council.cpp
/// 4.1535 boss_illidari_council (BossAI, DATA_ILLIDARI_COUNCIL): the four members share its health. ACTION_START_ENCOUNTER (a
/// member's engage): Empyreal Balance - with all four members found each gets a quarter of its maximum and current health,
/// otherwise it evades; every 3.2 s Empyreal Equivalency sets each member to a quarter of its health; a member may say the
/// aggro line (33 % each in turn, as AC's check never forces one); every member is in combat with the zone. A member's damage
/// is its damage (Shared Rule), a member's heal its heal; at its own death blow the encounter ends: the encounter credit, every
/// living member killed by it, then itself. ACTION_ENRAGE sends Berserk to every member. It evades with no character within
/// 150 yd; every member evades with it.
/// Deviations: Empyreal Balance / Equivalency (41499 / 41333, spell scripts) and Shared Rule (41342 / 41343) are refused - the
/// port sets the members' health and moves the damage and heals itself; Balance's lowered player damage requirement is not
/// carried.
struct PortIllidariCouncil : LocalBossAI {
    enum : int32_t { kActionStart=1, kActionEnd=2, kActionEnrage=3 };
    bool active=false,ending=false;
    using LocalBossAI::LocalBossAI;
    std::vector<LocalRealmNpc*> members() {
        std::vector<LocalRealmNpc*> out;
        for(const uint32_t e:{kLocalGathios,kLocalZerevor,kLocalMalande,kLocalVeras})
            if(auto* m=g.bt3Creature(me().mapId,me().instanceId,e))out.push_back(m);
        return out;
    }
    void reset() override {active=ending=false;scheduler.cancelAll();LocalBossAI::reset();}
    void enterEvadeMode() override {
        for(auto* m:members())if(!m->dead)enterEvadeModeOf(*m);
        active=false;
        LocalBossAI::enterEvadeMode();
    }
    void equivalency() {
        auto list=members();
        if(list.size()!=4)return;
        for(auto* m:list)if(!m->dead)m->health=std::max<uint32_t>(1,me().health/4);
    }
    void doAction(int32_t param) override {
        if(param==kActionStart) {
            if(active)return;
            auto list=members();
            uint32_t alive=0;for(auto* m:list)if(!m->dead&&distance2(m->x,m->y,m->z,me().x,me().y,me().z)<=28.f*28.f)++alive;
            if(alive!=4){enterEvadeMode();return;} // spell_illidari_council_empyreal_balance's AfterCast
            active=true;
            if(const auto* b=instanceBoss())setBossState(b->bossId,kLocalBossInProgress);
            for(auto* m:list){m->maxHealth=std::max<uint32_t>(1,me().maxHealth/4);m->health=std::max<uint32_t>(1,me().health/4);}
            scheduleTimedEvent(3200,3200,[this]{equivalency();},3200);
            bool spoken=false;
            for(auto* m:list) {
                if(!spoken&&urand(0,99)<33){spoken=true;talkBy(*m,0);}
                g.smartSetInCombatWithZone(*m,0.f,players());
            }
        } else if(param==kActionEnrage) {
            for(auto* m:members())if(!m->dead)doActionOf(*m,kActionEnrage);
        } else if(param==kActionEnd) {
            if(ending)return;
            ending=true;active=false;
            for(auto* m:members())if(!m->dead)g.killNpcByNpc(*m,me(),players());
            g.killNpcByNpc(me(),me(),players());
        }
    }
    /// Shared Rule (dmg): a member's damage on its health.
    void sharedDamage(uint32_t damage) {
        if(ending||me().dead)return;
        if(me().health<=damage){me().health=1;doAction(kActionEnd);return;}
        me().health-=damage;
    }
    /// Shared Rule (heal).
    void sharedHeal(uint32_t heal){if(!ending&&!me().dead)me().health=uint32_t(std::min<uint64_t>(me().maxHealth,uint64_t(me().health)+heal));}
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(me().health<=damage){damage=me().health?me().health-1:0;doAction(kActionEnd);}
    }
    void updateAI(uint32_t diff) override {
        if(!active)return;
        if(g.bt3PlayersNear(me(),150.f,players()).empty()){enterEvadeMode();return;}
        scheduler.update(diff);
    }
};

/// 4.1535 boss_illidari_council_memberAI: its damage goes to the council (Shared Rule) and never kills it; its evade makes the
/// council evade; ACTION_ENRAGE: Berserk 41924 and the enrage line; slay and death lines; its engage starts the encounter.
struct PortCouncilMember : LocalCreatureAI {
    enum : uint8_t { kSayAggro=0, kSayEnrage=1, kSaySpecial=2, kSaySlay=3, kSayDeath=4 };
    uint64_t council=0;
    // P16 boss_illidari_council_memberAI's SetBoundary(GetBossBoundary(DATA_ILLIDARI_COUNCIL 7)).
    PortCouncilMember(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n){setBoundary(7);}
    PortIllidariCouncil* councilAI() {
        auto* c=g.bt3Creature(me().mapId,me().instanceId,kLocalIllidariCouncil);
        return c&&!c->dead?dynamic_cast<PortIllidariCouncil*>(g.bindAI(*c,players())):nullptr;
    }
    void reset() override {scheduler.cancelAll();events.reset();}
    void enterEvadeMode() override {
        if(council) {
            council=0; // the owner cleared first: no evade loop
            if(auto* c=councilAI())c->enterEvadeMode();
        }
        LocalCreatureAI::enterEvadeMode();
    }
    void doAction(int32_t param) override {
        if(param==PortIllidariCouncil::kActionEnrage){doCastSelf(41924,true);talk(kSayEnrage);}
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        const uint32_t dealt=damage;
        if(me().health<=damage)damage=me().health?me().health-1:0;
        if(auto* c=councilAI())c->sharedDamage(dealt);
        if(me().dead)damage=0;
    }
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void justDied(uint64_t) override {talk(kSayDeath);}
    void justEngagedWith(uint64_t) override {
        if(auto* c=councilAI()){council=c->guid;c->doAction(PortIllidariCouncil::kActionStart);}
        startEvents();
    }
    virtual void startEvents(){}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// port 22949 boss_gathios_the_shatterer Outland/BlackTemple/boss_illidari_council.cpp
/// 4.1535 boss_gathios_the_shatterer. Engaged: a blessing every 15 s from 10 s at a member (Malande at 50 %, else Veras at 20 %
/// unless vanished, else Gathios or Zerevor), alternating Protection and Spell Warding; Devotion / Chromatic Resistance Aura
/// alternating every 60 s from the pull; Consecration every 30 s from 4 s (special line at 50 %); Hammer of Justice every 20 s
/// from 6 s at his victim when it is a character 10-40 yd away (retried until it is); Seal of Command / Blood alternating every
/// 20 s from 2 s; Judgement every 16-20 s from 15 s.
/// Deviations: Blessing of Protection 41450 is refused (a spell group / link case) and not cast - its turn still alternates;
/// Seal of Command 41469 is refused (its proc definition) - its turn holds the seal for the judgement without the aura; Judgement
/// (41467, spell_illidari_council_judgement: the seal's EFFECT_2 amount is cast at the target and the seal goes) is the port's:
/// Seal of Blood gives Judgement of Blood 41461, Seal of Command Judgement of Command 41470, each held seal 30 s.
struct PortGathiosTheShatterer : PortCouncilMember {
    enum : uint32_t { kSpellWarding=41451, kConsecration=41541, kHammerOfJustice=41468, kSealOfBlood=41459, kChromatic=41453,
                      kDevotion=41452, kJudgementOfBlood=41461, kJudgementOfCommand=41470 };
    bool toggleBlessing=false,toggleAura=false,toggleSeal=false;
    uint32_t seal=0,sealMs=0; // 41459 or 41469 held for the judgement
    PortGathiosTheShatterer(Impl& o,const LocalRealmNpc& n):PortCouncilMember(o,n){toggleBlessing=urand(0,1);toggleAura=urand(0,1);toggleSeal=urand(0,1);}
    LocalRealmNpc* selectCouncilMember() {
        if(urand(0,99)<50)return g.bt3Creature(me().mapId,me().instanceId,kLocalMalande);
        if(urand(0,99)<20)if(auto* v=g.bt3Creature(me().mapId,me().instanceId,kLocalVeras);v&&!unitHasAura(v->guid,41476))return v;
        return g.bt3Creature(me().mapId,me().instanceId,urand(0,1)?kLocalGathios:kLocalZerevor);
    }
    void startEvents() override {
        scheduleTimedEvent(10000,10000,[this]{
            if(auto* m=selectCouncilMember();m&&!m->dead){if(!toggleBlessing)castSpell(m->guid,kSpellWarding);toggleBlessing=!toggleBlessing;}
        },15000);
        scheduleTimedEvent(1,1,[this]{doCastSelf(toggleAura?kDevotion:kChromatic);toggleAura=!toggleAura;},60000);
        scheduleTimedEvent(4000,4000,[this]{if(urand(0,99)<50)talk(kSaySpecial);doCastSelf(kConsecration);},30000);
        scheduler.schedule(6000,[this](LocalTaskContext& c){
            if(auto* p=playerUnit(victim())) {
                const float d=distanceTo(p->guid);
                if(d>=10.f&&d<=40.f){castSpell(p->guid,kHammerOfJustice);c.repeat(20000);return;}
            }
            c.repeat(500);
        });
        scheduleTimedEvent(2000,2000,[this]{
            if(toggleSeal){seal=41469;} else {doCastSelf(kSealOfBlood);seal=kSealOfBlood;}
            sealMs=30000;toggleSeal=!toggleSeal;
        },20000);
        scheduleTimedEvent(15000,15000,[this]{
            if(!seal||!victim())return;
            castSpell(victim(),seal==kSealOfBlood?kJudgementOfBlood:kJudgementOfCommand,true);
            if(seal==kSealOfBlood)removeAurasDueToSpell(kSealOfBlood);
            seal=0;
        },16000,20000);
    }
    void updateAI(uint32_t diff) override {
        if(sealMs){sealMs=sealMs>diff?sealMs-diff:0;if(!sealMs)seal=0;}
        PortCouncilMember::updateAI(diff);
    }
};

// port 22950 boss_high_nethermancer_zerevor Outland/BlackTemple/boss_illidari_council.cpp
/// 4.1535 boss_high_nethermancer_zerevor. Engaged: Flamestrike at a random character within 100 yd every 40 s from 25 s (special
/// line at 50 %); Arcane Bolt at his victim every 3 s from 15 s; Blizzard at a random character every 40 s from 5 s; Arcane
/// Explosion every 10 s from 10 s while a character is within 10 yd.
/// Deviations: Dampen Magic (41478, his reset and expiry recast) is refused and not cast; AttackStartCaster at 20 yd is not
/// carried - he chases into melee.
struct PortHighNethermancerZerevor : PortCouncilMember {
    enum : uint32_t { kFlamestrike=41481, kBlizzard=41482, kArcaneBolt=41483, kArcaneExplosion=41524 };
    using PortCouncilMember::PortCouncilMember;
    void startEvents() override {
        scheduleTimedEvent(25000,25000,[this]{if(urand(0,99)<50)talk(kSaySpecial);doCastRandomTarget(kFlamestrike,0,100.f);},40000);
        scheduleTimedEvent(15000,15000,[this]{doCastVictim(kArcaneBolt);},3000);
        scheduleTimedEvent(5000,5000,[this]{doCastRandomTarget(kBlizzard,0,100.f);},40000);
        scheduleTimedEvent(10000,10000,[this]{if(selectTarget(Select::Random,0,10.f))doCastAOE(kArcaneExplosion);},10000);
    }
};

// port 22951 boss_lady_malande Outland/BlackTemple/boss_illidari_council.cpp
/// 4.1535 boss_lady_malande (no melee). Engaged: Reflective Shield every 40 s from 10 s (special line at 50 %); Circle of Healing
/// every 20 s from 20 s; Divine Wrath at a random character within 100 yd every 20 s from 5 s; Empowered Smite at her victim
/// every 3 s from 15 s.
/// Deviations: Reflective Shield (41475, spell_illidari_council_reflective_shield_aura) is refused - the port holds its 25000
/// absorb for 20 s: damage to her is absorbed first and half of each absorbed part comes back at the attacker as 33619's holy
/// damage; Circle of Healing (41455, spell_illidari_council_circle_of_healing) is refused - every living member within 28 yd
/// counts as healed for 95000 and the sum is the council's heal (Shared Rule); the heal visual is not cast; her 20 yd chase
/// distance is not carried.
struct PortLadyMalande : PortCouncilMember {
    enum : uint32_t { kReflectiveShieldDamage=33619, kDivineWrath=41472, kEmpoweredSmite=41471 };
    uint32_t shield=0,shieldMs=0;
    using PortCouncilMember::PortCouncilMember;
    void reset() override {PortCouncilMember::reset();shield=shieldMs=0;}
    void startEvents() override {
        scheduleTimedEvent(10000,10000,[this]{if(urand(0,99)<50)talk(kSaySpecial);shield=25000;shieldMs=20000;},40000);
        scheduleTimedEvent(20000,20000,[this]{
            uint32_t healed=0;
            for(const uint32_t e:{kLocalGathios,kLocalZerevor,kLocalMalande,kLocalVeras})
                if(auto* m=g.bt3Creature(me().mapId,me().instanceId,e);m&&!m->dead&&distance2(m->x,m->y,m->z,me().x,me().y,me().z)<=28.f*28.f)healed+=95000;
            if(auto* c=councilAI())c->sharedHeal(healed);
        },20000);
        scheduleTimedEvent(5000,5000,[this]{if(const uint64_t t=selectTarget(Select::Random,0,100.f))castSpell(t,kDivineWrath);},20000);
        scheduleTimedEvent(15000,15000,[this]{doCastVictim(kEmpoweredSmite);},3000);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(shield&&damage) {
            const uint32_t absorbed=std::min(shield,damage);
            shield-=absorbed;damage-=absorbed;
            if(auto* p=playerUnit(attacker);p&&absorbed>=2)g.npcAuraDamage(me(),*p,kReflectiveShieldDamage,2,absorbed/2,players(),false);
        }
        PortCouncilMember::damageTaken(attacker,damage);
    }
    void updateAI(uint32_t diff) override {
        if(shieldMs){shieldMs=shieldMs>diff?shieldMs-diff:0;if(!shieldMs)shield=0;}
        if(!updateVictim())return;
        scheduler.update(diff);
    }
};

// port 22952 boss_veras_darkshadow Outland/BlackTemple/boss_illidari_council.cpp
/// 4.1535 boss_veras_darkshadow. Engaged: every 60 s from 10 s Deadly Strike and Vanish (special line at 50 %), Vanish Out 29 s
/// later; after 15 minutes the threat resets and the council's ACTION_ENRAGE. No melee until Vanish Out.
/// Deviations: Deadly Strike (41480, spell_illidari_council_deadly_strike_aura: every 5 s for 25 s a random character within 100
/// yd gets Deadly Poison 41485 and Envenom 41487 1.5-3.5 s later, which removes the poison) is refused - the port does it: the
/// poison's 1000 nature damage every second for 4 s (41485 is refused too; its Veras Vanish Effect summon is not carried) and
/// Envenom cast as is; Vanish Out (41479, a proc definition) is refused - Vanish goes and he moves to a random point within 9 yd
/// (its stun of himself is not carried); dual wield is the template's.
struct PortVerasDarkshadow : PortCouncilMember {
    enum : uint32_t { kDeadlyPoison=41485, kEnvenom=41487, kVanish=41476 };
    struct Poison { uint64_t target=0; uint32_t ticks=4, tick=1000, envenom=0; };
    std::vector<Poison> poisons;
    uint32_t deadlyStrikeMs=0,deadlyTickMs=0,vanishOutMs=0;
    using PortCouncilMember::PortCouncilMember;
    void reset() override {PortCouncilMember::reset();poisons.clear();deadlyStrikeMs=deadlyTickMs=vanishOutMs=0;}
    void startEvents() override {
        scheduleTimedEvent(10000,10000,[this]{
            if(urand(0,99)<50)talk(kSaySpecial);
            deadlyStrikeMs=25000;deadlyTickMs=5000; // 41480: PERIODIC_TRIGGER_SPELL 5000 ms, 25 s
            doCastSelf(kVanish);
            vanishOutMs=29000;
        },60000);
        scheduler.schedule(15u*60000u,[this](LocalTaskContext&){
            resetAllThreat();
            if(auto* c=councilAI())c->doAction(PortIllidariCouncil::kActionEnrage);
        });
    }
    void updateAI(uint32_t diff) override {
        if(deadlyStrikeMs) {
            deadlyStrikeMs=deadlyStrikeMs>diff?deadlyStrikeMs-diff:0;
            if(deadlyTickMs<=diff) {
                deadlyTickMs+=5000-diff;
                if(const uint64_t t=selectTarget(Select::Random,0,100.f,true))poisons.push_back({t,4,1000,1500+urand(0,2000)});
            } else deadlyTickMs-=diff;
        }
        for(auto it=poisons.begin();it!=poisons.end();) {
            auto* p=playerUnit(it->target);
            if(!p||p->dead||!p->health){it=poisons.erase(it);continue;}
            if(it->envenom) {
                if(it->envenom<=diff){it->envenom=0;castSpell(p->guid,kEnvenom,true);it=poisons.erase(it);continue;} // the poison goes
                it->envenom-=diff;
            }
            if(it->tick<=diff){it->tick+=1000-diff;g.npcAuraDamage(me(),*p,kDeadlyPoison,8,1000,players(),false);if(--it->ticks==0&&!it->envenom){it=poisons.erase(it);continue;}}
            else it->tick-=diff;
            ++it;
        }
        if(vanishOutMs) {
            if(vanishOutMs<=diff) {
                vanishOutMs=0;
                removeAurasDueToSpell(kVanish);
                const float a=float(urand(0,6283))/1000.f,r=float(urand(0,900))/100.f;
                nearTeleportTo(me().x+r*std::cos(a),me().y+r*std::sin(a),me().z,me().orientation);
            } else vanishOutMs-=diff;
        }
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting()||vanishOutMs)return;
        doMeleeAttackIfReady();
    }
};
