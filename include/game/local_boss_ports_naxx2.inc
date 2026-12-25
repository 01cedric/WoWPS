// boss ports: the rest of Naxxramas (map 533): boss_grobbulus with boss_grobbulus_poison_cloud, boss_gothik with
// npc_boss_gothik_minion, boss_kelthuzad with boss_kelthuzad_minion, boss_sapphiron, boss_thaddius with
// boss_thaddius_summon and npc_tesla (AzerothCore 4e80596 Northrend/Naxxramas). The encounter states and the stored
// creatures are the generated instance tables (instance_naxxramas' ObjectData and SetBossNumber); the instance script's
// Immortal / Hundred Club achievement data and the Sapphiron birth / Kel'Thuzad portal object states are not kept.
//
// Spells the generator refuses are carried by the ports, each named where it is: the damage of a refused spell is dealt
// as that spell's damage (osony::carriedDamage: the spell's school and its Spell.dbc base points and die sides) at the
// targets its implicit targets would pick, with no aura, stun, knockback or visual of its own. Timings are 10-man.

struct naxx2 {
static constexpr uint32_t kMap=533;
/// The point lies within `r` yards of (x,y,z).
static bool near(const LocalRealmPlayer& p,float x,float y,float z,float r){return distance2(p.x,p.y,p.z,x,y,z)<=r*r;}
/// A random living character of the creature's instance (nullptr when none).
static LocalRealmPlayer* randomPlayer(LocalCreatureAI& ai,float x,float y,float z,float range) {
    std::vector<LocalRealmPlayer*> list;
    for(auto* p:osony::instancePlayers(ai))if(range<=0.f||near(*p,x,y,z,range))list.push_back(p);
    return list.empty()?nullptr:list[ai.urand(0,uint32_t(list.size()-1))];
}
};

// ================================================================ Grobbulus

// port 15931 boss_grobbulus Northrend/Naxxramas/boss_grobbulus.cpp
// Grobbulus. JustEngagedWith: the Stitched Giants within 300 yd attack the puller, zone combat, Poison Cloud at 15 s
// (15 s), Mutating Injection at 20 s (6 s + 120 ms per health percent), Slime Spray at 10 s (20 s, his emote), Berserk at
// 12 min. Out of combat at his sewer spot (3178, -3305, 319) he bombards a Sewage Slime every 5 s while none of his lives.
// Deviations:
//  * Poison Cloud 28240 and Bombard Slime 28280 (refused summons) are summoned by the port (16363 at his feet for 62 s,
//    16375 at the reference's random point for 26 s).
//  * Slime Spray 28157 (its spell script summons the slimes) is carried: 6300-7701 nature at the characters within 45 yd
//    in his front cone (TARGET_UNIT_CONE_ENEMY_24), each hit summoning a Fallout Slime (16290) there in zone combat.
//  * Mutating Injection 28169 (its aura script) is carried as a mark: 10 s later (or at its death) Mutagen Explosion
//    28206 (9500-10501 nature at the characters within 20 yd of the marked one) and a Poison Cloud at the marked character
//    (spell_grobbulus_mutating_injection_aura); the aura and its dispel ending it early are not shown.
struct PortGrobbulus : LocalBossAI {
    enum : uint32_t { kBerserk=26662,kSlimeSprayCarried=28157,kMutagenExplosion=28206,kCloud=16363,kSewageSlime=16375,
                      kFalloutSlime=16290,kStitchedGiant=16025 };
    enum : uint32_t { evBerserk=1,evPoisonCloud=2,evSlimeSpray=3,evMutatingInjection=4 };
    enum : uint8_t { kEmoteSlime=0 };
    uint32_t dropSludgeMs=0;
    std::map<uint64_t,uint32_t> injected; // marked character -> ms left
    using LocalBossAI::LocalBossAI;
    void reset() override {dropSludgeMs=0;injected.clear();LocalBossAI::reset();}
    void justEngagedWith(uint64_t who) override {
        _justEngagedWith();
        for(auto* c:creaturesWithEntryInRange(kStitchedGiant,300.f))attackStart(*c,who);
        setInCombatWithZone();
        events.schedule(evPoisonCloud,15000);events.schedule(evMutatingInjection,20000);
        events.schedule(evSlimeSpray,10000);events.schedule(evBerserk,raidMode(720000u,540000u)); // 4.1637 RAID_MODE(720s, 540s)
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);if(s.entry==kFalloutSlime)doZoneInCombat(&s);}
    void explode(uint64_t guid) {
        auto* p=playerUnit(guid);if(!p)return;
        osony::carriedDamageAround(*this,p->x,p->y,p->z,20.f,kMutagenExplosion,8,9500,10501);
        summon(kCloud,p->x,p->y,p->z,0.f,kLocalSummonTimed,62000);
    }
    void justDied(uint64_t k) override {for(const auto& [g_,ms]:injected)explode(g_);injected.clear();LocalBossAI::justDied(k);}
    void updateAI(uint32_t diff) override {
        dropSludgeMs+=diff;
        if(!engaged()&&dropSludgeMs>=5000) {
            if(distance2(me().x,me().y,me().z,3178.f,-3305.f,319.f)<=25.f&&!summonsHaveEntry(kSewageSlime))
                summon(kSewageSlime,3128.96f+float(int(urand(0,40))-20),-3312.96f+float(int(urand(0,40))-20),293.25f,0.f,kLocalSummonTimed,26000);
            dropSludgeMs=0;
        }
        if(!updateVictim())return;
        for(auto it=injected.begin();it!=injected.end();) {
            if(it->second<=diff){const uint64_t t=it->first;it=injected.erase(it);explode(t);}
            else{it->second-=diff;++it;}
        }
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evPoisonCloud:summon(kCloud,me().x,me().y,me().z,0.f,kLocalSummonTimed,62000);events.repeat(15000);break;
                case evBerserk:doCastSelf(kBerserk,true);break;
                case evSlimeSpray:
                    talk(kEmoteSlime);
                    for(auto* p:osony::instancePlayers(*this))
                        if(naxx2::near(*p,me().x,me().y,me().z,45.f)&&osony::inFront(me(),p->x,p->y,float(M_PI)/2.f)) {
                            osony::carriedDamage(*this,*p,kSlimeSprayCarried,8,6300,7701);
                            summon(kFalloutSlime,p->x,p->y,p->z,0.f,kLocalSummonCorpseTimed,10000);
                        }
                    events.repeat(20000);
                    break;
                case evMutatingInjection: {
                    std::vector<LocalRealmPlayer*> list;
                    for(auto* p:osony::instancePlayers(*this))if(!injected.count(p->guid)&&naxx2::near(*p,me().x,me().y,me().z,100.f))list.push_back(p);
                    if(!list.empty())injected[list[urand(0,uint32_t(list.size()-1))]->guid]=10000;
                    events.repeat(6000+uint32_t(120.f*float(me().health)*100.f/float(std::max<uint32_t>(1,me().maxHealth))));
                    break;
                }
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 16363 boss_grobbulus_poison_cloud Northrend/Naxxramas/boss_grobbulus.cpp
// Grobbulus Cloud: NullCreatureAI; 1 s after it appears its Poison aura (28158) starts, and its reach grows from
// 2 yd by 0.25 yd a second (15 yd after a minute). Deviation: Poison 28158 (a periodic trigger at an area the reference's
// spell_grobbulus_poison narrows to the cloud's own spot) is carried: every second Poison 28241 (2775-3226 nature) at
// the characters within the cloud's current reach.
struct PortGrobbulusCloud : LocalCreatureAI {
    enum : uint32_t { kPoisonCarried=28241 };
    uint32_t ageMs=0,tickMs=1000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {ageMs=0;tickMs=1000;setReactState(0);setCombatMovement(false);}
    void updateAI(uint32_t diff) override {
        ageMs+=diff;
        if(tickMs>diff){tickMs-=diff;return;}
        tickMs=1000;
        const float reach=std::min(15.f,2.f+0.00025f*float(ageMs));
        osony::carriedDamageAround(*this,me().x,me().y,me().z,reach,kPoisonCarried,8,2775,3226);
    }
};

// ================================================================ Gothik the Harvester

// port 16060 boss_gothik Northrend/Naxxramas/boss_gothik.cpp
// Gothik the Harvester. Reset: on his balcony (2642.139, -3386.959, 285.492), passive, immune to damage until the
// second phase. JustEngagedWith: zone combat, his four intro lines (0, 4, 9, 14 s), the waves from 30 s on
// (gothikWaves: trainees by two, knights, riders at the living side's six points, 10-man counts), the group check at
// 2 min (no character on one of the two sides opens the gate and sends every minion at the nearest character). After the
// last wave the second phase: his lines, Teleport Right to the living side, Shadow Bolt every 1 s, Harvest Soul at 5-15 s
// (15 s), a side swap every 20 s (Teleport Left / Right) while above 30 %; at 30 % the gate opens. A summon picks a random
// character on its own side (all of them once the gate is open). Out of his room he evades.
// Deviations:
//  * Teleport Left 28025 / Right 28026 are near teleports to their spell_target_position points.
//  * The dead side: a living minion's death (the Anchor spells through npc_gothik_trigger) summons its spectral
//    counterpart (trainee 16127, knight 16148, rider 16150 with horse 16149) at a random dead-side skull pile trigger
//    (16137 below z 280, y above the gate) for 15 s after death, as the trigger's SpellHit does; the anchor and skull
//    spells are not cast.
//  * The gate is opened by setting the inner gate's object state (go 181170) from the port.
struct PortGothik : LocalBossAI {
    enum : uint32_t { kHarvestSoul=28679,kShadowBolt=29317,kTrainee=16124,kKnight=16125,kRider=16126,kTrigger=16137 };
    enum : uint8_t { kSayIntro1=0,kSayIntro2=1,kSayIntro3=2,kSayIntro4=3,kSayPhaseTwo=4,kSayDeath=5,kSayKill=6,kEmotePhaseTwo=7,
                     kEmoteGateOpened=8 };
    enum : uint32_t { evSummonAdds=1,evHarvestSoul,evShadowBolt,evTeleport,evCheckHealth,evCheckPlayers,evIntro2,evIntro3,evIntro4,
                      evResumeAttack };
    static constexpr float kGateY=-3360.78f;
    static constexpr uint32_t kWaves[24][2]={{kTrainee,20000},{kTrainee,20000},{kTrainee,10000},{kKnight,10000},{kTrainee,15000},
        {kKnight,10000},{kTrainee,15000},{kTrainee,0},{kKnight,10000},{kRider,10000},{kTrainee,5000},{kKnight,15000},{kRider,0},
        {kTrainee,10000},{kKnight,10000},{kTrainee,10000},{kRider,5000},{kKnight,5000},{kTrainee,20000},{kRider,0},{kKnight,0},
        {kTrainee,15000},{kTrainee,29000},{0,0}};
    static constexpr float kLiving[6][3]={{2669.7f,-3428.76f,268.56f},{2692.1f,-3428.76f,268.56f},{2714.4f,-3428.76f,268.56f},
        {2669.7f,-3431.67f,268.56f},{2692.1f,-3431.67f,268.56f},{2714.4f,-3431.67f,268.56f}};
    bool secondPhase=false,gateOpened=false,lastTeleportDead=false;
    uint8_t waveCount=0;
    using LocalBossAI::LocalBossAI;
    static bool liveSide(float y){return y<kGateY;}
    void reset() override {
        setCombatMovement(true);setReactState(0);
        secondPhase=false;gateOpened=false;lastTeleportDead=false;waveCount=0;
        nearTeleportTo(2642.139f,-3386.959f,285.492f,6.265f);
        LocalBossAI::reset();
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();setInCombatWithZone();
        talk(kSayIntro1);
        events.schedule(evIntro2,4000);events.schedule(evIntro3,9000);events.schedule(evIntro4,14000);
        setCombatMovement(false);
        events.schedule(evSummonAdds,30000);events.schedule(evCheckPlayers,120000);
    }
    void sendAt(LocalRealmNpc& s) {
        LocalRealmPlayer* t=nullptr;
        if(gateOpened) {
            float best=200.f*200.f;
            for(auto* p:osony::instancePlayers(*this)){const float d=distance2(p->x,p->y,p->z,s.x,s.y,s.z);if(d<=best){best=d;t=p;}}
        } else {
            std::vector<LocalRealmPlayer*> list;
            for(auto* p:osony::instancePlayers(*this))if(liveSide(p->y)==liveSide(s.y))list.push_back(p);
            if(!list.empty())t=list[urand(0,uint32_t(list.size()-1))];
        }
        if(t){attackStart(s,t->guid);doZoneInCombat(&s);}
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);sendAt(s);}
    void killedUnit(uint64_t v) override {if(playerUnit(v)){talk(kSayKill);naxxImmortalKill(v);}} // 4.1877 IMMORTAL_FAIL
    void justDied(uint64_t k) override {LocalBossAI::justDied(k);talk(kSayDeath);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {if(!secondPhase)damage=0;LocalBossAI::damageTaken(attacker,damage);}
    /// npc_gothik_trigger::SpellHit: a dead minion's spectral counterpart at a random dead-side skull pile.
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        uint32_t a=0,b=0;
        if(s.entry==kTrainee)a=16127;else if(s.entry==kKnight)a=16148;else if(s.entry==kRider){a=16150;b=16149;}
        if(!a)return;
        std::vector<LocalRealmNpc*> piles;
        for(auto* t:creaturesWithEntryInRange(kTrigger,150.f))if(t->y>=kGateY&&t->z<=280.f)piles.push_back(t);
        if(piles.empty())return;
        auto* pile=piles[urand(0,uint32_t(piles.size()-1))];
        summon(a,pile->x,pile->y,pile->z,pile->orientation,kLocalSummonCorpseTimed,15000);
        if(b)summon(b,pile->x,pile->y,pile->z,pile->orientation,kLocalSummonCorpseTimed,15000);
    }
    void summonHelpers(uint32_t e) {
        const int i=e==kTrainee?0:(e==kKnight?3:4);
        summon(e,kLiving[i][0],kLiving[i][1],kLiving[i][2],1.6f,kLocalSummonCorpseTimed,0);
        if(e==kTrainee)summon(e,kLiving[1][0],kLiving[1][1],kLiving[1][2],1.6f,kLocalSummonCorpseTimed,0);
        // Is25ManRaid(): a third Living Trainee (PosSummonLiving[2]) and a second Living Knight (PosSummonLiving[5])
        if(e==kTrainee&&is25ManRaid())summon(e,kLiving[2][0],kLiving[2][1],kLiving[2][2],1.6f,kLocalSummonCorpseTimed,0);
        if(e==kKnight&&is25ManRaid())summon(e,kLiving[5][0],kLiving[5][1],kLiving[5][2],1.6f,kLocalSummonCorpseTimed,0);
    }
    bool groupSplit() {
        bool live=false,dead=false;
        for(auto* p:osony::instancePlayers(*this)) {
            if(p->x>2750.49f||p->x<2633.84f)continue;
            if(p->y<=kGateY&&p->y>=-3434.f)live=true;
            else if(p->y>=kGateY&&p->y<=-3285.f)dead=true;
        }
        return live&&dead;
    }
    void openGate() {
        if(gateOpened)return;
        gateOpened=true;talk(kEmoteGateOpened);
        setGoState(findNearestGameObject(181170,200.f),0); // GO_GOTHIK_INNER_GATE: GO_STATE_ACTIVE
    }
    void updateAI(uint32_t diff) override {
        if(me().x>2767.f||me().x<2618.f||me().y>-3285.f||me().y<-3435.f){enterEvadeModeOf(me());return;}
        if(!updateVictim())return;
        if(secondPhase&&me().npcReactState==2&&!gateOpened) {
            float vx,vy,vz;
            if(unitPosition(victim(),vx,vy,vz)&&liveSide(me().y)!=liveSide(vy)) {
                LocalRealmPlayer* t=nullptr;
                for(auto* p:osony::instancePlayers(*this))if(liveSide(p->y)==liveSide(me().y)){t=p;break;}
                if(t){resetAllThreat();addThreat(t->guid,1);me().targetGuid=t->guid;}
                else openGate();
            }
        }
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evIntro2:talk(kSayIntro2);break;
                case evIntro3:talk(kSayIntro3);break;
                case evIntro4:talk(kSayIntro4);break;
                case evShadowBolt:doCastVictim(kShadowBolt);events.repeat(1000);break;
                case evHarvestSoul:doCastSelf(kHarvestSoul);events.repeat(15000);break;
                case evTeleport: {
                    if(healthBelowPct(30))break;
                    interruptNonMeleeSpells();setReactState(0);resetAllThreat();
                    if(lastTeleportDead)nearTeleportTo(2705.95f,-3412.45f,267.688f,2.19126f); // Teleport Right 28026
                    else nearTeleportTo(2692.65f,-3321.06f,267.684f,4.70454f);              // Teleport Left 28025
                    lastTeleportDead=!lastTeleportDead;
                    events.cancel(evShadowBolt);events.schedule(evResumeAttack,2000);events.repeat(20000);
                    break;
                }
                case evResumeAttack:setReactState(2);events.schedule(evShadowBolt,0);break;
                case evCheckHealth:
                    if(healthBelowPct(30)){openGate();events.cancel(evTeleport);break;}
                    events.repeat(1000);
                    break;
                case evSummonAdds:
                    if(kWaves[waveCount][0]){summonHelpers(kWaves[waveCount][0]);events.repeat(kWaves[waveCount][1]);}
                    else {
                        secondPhase=true;talk(kSayPhaseTwo);talk(kEmotePhaseTwo);
                        nearTeleportTo(2705.95f,-3412.45f,267.688f,2.19126f);
                        setReactState(2);setCombatMovement(true);removeAllAuras();
                        events.schedule(evShadowBolt,1000);events.schedule(evHarvestSoul,urand(5000,15000));
                        events.schedule(evTeleport,20000);events.schedule(evCheckHealth,1000);
                    }
                    ++waveCount;
                    break;
                case evCheckPlayers:
                    if(!groupSplit()) {
                        openGate();
                        for(const auto id_:summons)if(auto* m=g.npc(id_);m&&!m->dead)sendAt(*m);
                    }
                    break;
                default:break;
            }
            if(casting())return;
        }
        if(secondPhase)doMeleeAttackIfReady();
    }
};

// port 16124 npc_boss_gothik_minion Northrend/Naxxramas/boss_gothik.cpp
// port 16125 npc_boss_gothik_minion Northrend/Naxxramas/boss_gothik.cpp
// port 16126 npc_boss_gothik_minion Northrend/Naxxramas/boss_gothik.cpp
// port 16127 npc_boss_gothik_minion Northrend/Naxxramas/boss_gothik.cpp
// port 16148 npc_boss_gothik_minion Northrend/Naxxramas/boss_gothik.cpp
// port 16149 npc_boss_gothik_minion Northrend/Naxxramas/boss_gothik.cpp
// port 16150 npc_boss_gothik_minion Northrend/Naxxramas/boss_gothik.cpp
// Gothik's minions: Unrelenting Trainee Death Plague (3 s, 4-7 s), Spectral Trainee Arcane Explosion at its victim
// within 20 yd (2.5 s), Unrelenting Death Knight Shadow Mark within 10 yd (3 s, 5-7 s), Spectral Death Knight Whirlwind
// within 10 yd (2 s, 4-6 s), Unrelenting Rider Shadow Bolt Volley (3 s, 5 s), Spectral Rider Drain Life within 20 yd
// (2-3.5 s, 8-12 s) and Unholy Frenzy (5-9 s, 15-17 s), Spectral Horse Stomp within 10 yd (2-5 s, 4-9 s).
// Deviations: Shadow Bolt Volley 27831 (spell_gothik_shadow_bolt_volley hits only Shadow-Marked characters) is carried:
// 3800-4201 shadow at the characters within 100 yd the rider's knights marked; Stomp 27993 (refused) is carried as its
// damage (2313-2688 physical at the characters within 10 yd), without its slow. The dead-side summons come from Gothik's
// port (see there); a minion's Anchor cast at its death is not cast.
struct PortGothikMinion : LocalCreatureAI {
    enum : uint32_t { kDeathPlague=55604,kArcaneExplosion=27989,kShadowMark=27825,kWhirlwind=56408,kVolleyCarried=27831,
                      kDrainLife=27994,kUnholyFrenzy=55648,kStompCarried=27993 };
    enum : uint32_t { evDeathPlague=1,evArcaneExplosion,evShadowMark,evWhirlwind,evVolley,evDrainLife,evUnholyFrenzy,evStomp };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();setReactState(2);}
    void justEngagedWith(uint64_t) override {
        switch(entry) {
            case 16124:events.schedule(evDeathPlague,3000);break;
            case 16127:events.schedule(evArcaneExplosion,2500);break;
            case 16125:events.schedule(evShadowMark,3000);break;
            case 16148:events.schedule(evWhirlwind,2000);break;
            case 16126:events.schedule(evVolley,3000);break;
            case 16150:events.schedule(evDrainLife,urand(2000,3500));events.schedule(evUnholyFrenzy,urand(5000,9000));break;
            case 16149:events.schedule(evStomp,urand(2000,5000));break;
            default:break;
        }
    }
    bool victimWithin(float r){return victim()&&distanceTo(victim())<=r;}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evDeathPlague:doCastVictim(kDeathPlague);events.repeat(urand(4000,7000));break;
                case evArcaneExplosion:if(victimWithin(20.f))doCastVictim(kArcaneExplosion);events.repeat(2500);break;
                case evShadowMark:if(victimWithin(10.f))doCastVictim(kShadowMark);events.repeat(urand(5000,7000));break;
                case evWhirlwind:if(victimWithin(10.f))doCastVictim(kWhirlwind);events.repeat(urand(4000,6000));break;
                case evVolley:
                    for(auto* p:osony::instancePlayers(*this))
                        if(naxx2::near(*p,me().x,me().y,me().z,100.f)&&unitHasAura(p->guid,kShadowMark))osony::carriedDamage(*this,*p,kVolleyCarried,32,3800,4201);
                    events.repeat(5000);
                    break;
                case evDrainLife:if(victimWithin(20.f))doCastVictim(kDrainLife);events.repeat(urand(8000,12000));break;
                case evUnholyFrenzy:addAura(kUnholyFrenzy,guid);events.repeat(urand(15000,17000));break;
                case evStomp:
                    if(victimWithin(10.f))osony::carriedDamageAround(*this,me().x,me().y,me().z,10.f,kStompCarried,1,2313,2688);
                    events.repeat(urand(4000,9000));
                    break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// ================================================================ Kel'Thuzad

// port 15990 boss_kelthuzad Northrend/Naxxramas/boss_kelthuzad.cpp
// Kel'Thuzad. He engages a character within 50 yd. Phase 1: his summon line, not attackable and rooted, his channel;
// the gate group (three abominations, a soul weaver, six soldiers) after 5 s; a soldier every 3.1 s, an abomination every
// 18.5 s and a soul weaver every 30 s at a random pool point, each at a random character. At 228 s phase 2: his lines, the
// out-of-combat minions despawn, attackable; Frostbolt at 2-10 s (2-10 s), Frostbolt volley at 15-30 s (15-30 s), Detonate
// Mana at 30 s (30 s, a random character with mana, his line), Shadow Fissure at 25 s (25 s), Frost Blast at 45 s (45 s,
// his line), and from 45 % his request for aid, the Lich King's answer 5 s later and two Guardians of Icecrown at 10 s and
// 15 s at the far and middle pool points. Berserk at 15 min. On death the guardians flee (their line) and stop.
// Deviations:
//  * The 72 idle room minions of SpawnHelpers' six groups are not summoned (the shared summon budget); the gate group is.
//  * Detonate Mana 27819 (its aura script) is carried: 10 % of the character's maximum mana taken, and 10 times that as
//    Mana Detonation 27820 shadow at the characters within 10 yd of it.
//  * Shadow Fissure 27810 (summons 16129, trigger_periodic) is carried: 5 s after it opens at the character's spot, Void
//    Blast 27812 (99001-141000 shadow) at the characters within 4 yd of it.
//  * Frost Blast 27808 (its target script) is carried: the character and those within 10 yd of it take 26 % of their
//    maximum health each second for 4 s (29879); the stun is not applied.
//  * 4.1900 Chains of Kel'Thuzad (28410, 25-man only: Is25ManRaid() at phase two, 90 s) are carried as his line and three
//    random characters within 200 yd (not already chained) held for the chains' 20 s - the charm that turns them on their
//    raid (and its damage / healing bonus) is not available locally. The floor and portal objects' states are not set.
struct PortKelThuzad : LocalBossAI {
    enum : uint32_t { kFrostboltSingle=28478,kFrostboltMulti=28479,kBerserk=28498,kChannel=29423,kManaDetonation=27820,kVoidBlast=27812,
                      kFrostBlastTick=29879,kSoldier=16427,kAbomination=16428,kWeaver=16429,kGuardian=16441,kLichKing=16980 };
    enum : uint8_t { kSayTaunt=6,kSayAggro=7,kSaySlay=8,kSayDeath=9,kSayFrostBlast=11,kSayRequestAid=12,kEmotePhaseTwo=13,
                     kSaySummonMinions=14,kSaySpecial=15,kSayAnswerRequest=3,kEmoteGuardianFlee=0,kEmoteGuardianAppear=1 };
    enum : uint32_t { evSummonSoldier=1,evSummonAbom,evSummonWeaver,evPhase2,evFrostboltSingle,evFrostboltMulti,evDetonateMana,evPhase3,
                      evLichKingSay,evShadowFissure,evFrostBlast,evSummonGuardian,evEnrage,evSpawnPool,evChains };
    static constexpr float kPool[7][4]={{3783.272705f,-5062.697266f,143.711203f,3.617599f},{3730.291260f,-5027.239258f,143.956909f,4.461900f},
        {3683.868652f,-5057.281250f,143.183884f,5.237086f},{3759.355225f,-5174.128418f,143.802383f,2.170104f},
        {3700.724365f,-5185.123047f,143.928024f,1.309310f},{3665.121094f,-5138.679199f,143.183212f,0.604023f},
        {3651.729980f,-5092.620117f,143.380005f,6.050000f}};
    bool phase2=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        phase2=false;setUnitFlag(kLocalUnitFlagNonAttackable,false);setCombatMovement(true);setReactState(2);LocalBossAI::reset();despawnSummons();
        if(!engaged()&&!self->dead){instanceCounter(16428,-1);setInstanceCriteria(7614,7615,false);} // 4.1871 NOT_STARTED: _abominationsKilled = 0
    }
    void moveInLineOfSight(uint64_t who) override {
        if(engaged())return;
        if(auto* p=playerUnit(who);p&&!p->dead&&distanceTo(who)<=50.f)attackStart(me(),who);
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSaySummonMinions);
        setUnitFlag(kLocalUnitFlagNonAttackable,true);setCombatMovement(false);setReactState(0);
        doCastSelf(kChannel);
        events.schedule(evSpawnPool,5000);events.schedule(evSummonSoldier,6400);events.schedule(evSummonAbom,10000);
        events.schedule(evSummonWeaver,12000);events.schedule(evPhase2,228000);events.schedule(evEnrage,900000);
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v)){talk(kSaySlay);naxxImmortalKill(v);}} // 4.1877 IMMORTAL_FAIL
    void justDied(uint64_t k) override {
        LocalBossAI::justDied(k);
        bool said=false;
        for(const auto id:summons)if(auto* m=g.npc(id);m&&!m->dead&&m->entry==kGuardian) {
            if(!said){talkBy(*m,kEmoteGuardianFlee);said=true;}
            doActionOf(*m,4);
        }
        talk(kSayDeath);
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void summonHelper(uint32_t e) {
        const auto& p=kPool[urand(0,6)];
        if(auto* c=summon(e,p[0],p[1],p[2],p[3],kLocalSummonCorpseTimed,20000))
            if(auto* t=naxx2::randomPlayer(*this,me().x,me().y,me().z,100.f))attackStart(*c,t->guid);
    }
    void spawnGate() {
        static constexpr float kGate[10][4]={{3656.19f,-5093.78f,143.33f,6.08f},{3657.94f,-5087.68f,143.60f,6.08f},{3655.48f,-5100.05f,143.53f,6.08f},
            {3651.73f,-5092.62f,143.38f,6.05f},{3660.17f,-5092.45f,143.37f,6.07f},{3659.39f,-5096.21f,143.29f,6.07f},{3659.29f,-5090.19f,143.48f,6.07f},
            {3657.43f,-5098.03f,143.41f,6.07f},{3654.36f,-5090.51f,143.48f,6.09f},{3653.35f,-5095.91f,143.41f,6.09f}};
        for(uint32_t i=0;i<10;++i)summon(i<3?kAbomination:(i==3?kWeaver:kSoldier),kGate[i][0],kGate[i][1],kGate[i][2],kGate[i][3],kLocalSummonCorpseTimed,2000);
    }
    void frostBlast(uint64_t target) {
        float x,y,z;if(!unitPosition(target,x,y,z))return;
        std::vector<uint64_t> hit;
        for(auto* p:osony::instancePlayers(*this))if(naxx2::near(*p,x,y,z,10.f))hit.push_back(p->guid);
        for(uint32_t i=1;i<=4;++i)scheduler.schedule(1000*i,[this,hit](LocalTaskContext&){
            for(const auto id:hit)if(auto* p=playerUnit(id);p&&!p->dead){const uint32_t d=p->maxHealth*26/100;g.soloUnscaledHit([&]{osony::carriedDamage(*this,*p,kFrostBlastTick,16,d,d);}); /* Solo-Balance: a share of health or an already scaled amount, never scaled again */}
        });
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        scheduler.update(diff);
        if(phase2&&casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evSpawnPool:spawnGate();break;
                case evSummonSoldier:summonHelper(kSoldier);events.repeat(3100);break;
                case evSummonAbom:summonHelper(kAbomination);events.repeat(18500);break;
                case evSummonWeaver:summonHelper(kWeaver);events.repeat(30000);break;
                case evPhase2:
                    talk(kEmotePhaseTwo);talk(kSayAggro);
                    events.reset();phase2=true;
                    for(const auto id_:summons)if(auto* m=g.npc(id_);m&&!m->dead&&!creatureEngaged(*m))despawnOrUnsummon(*m);
                    setUnitFlag(kLocalUnitFlagNonAttackable,false);setCombatMovement(true);interruptNonMeleeSpells();setReactState(2);
                    events.schedule(evFrostboltSingle,urand(2000,10000));events.schedule(evFrostboltMulti,urand(15000,30000));
                    events.schedule(evDetonateMana,30000);events.schedule(evPhase3,1000);events.schedule(evShadowFissure,25000);
                    events.schedule(evFrostBlast,45000);events.schedule(evEnrage,900000-228000);
                    if(is25ManRaid())events.schedule(evChains,90000); // 4.1900 Is25ManRaid(): EVENT_CHAINS
                    break;
                case evChains:
                    for(int i=0;i<3;++i) // SelectTarget(Random, 0, 200, true, false, -SPELL_CHAINS_OF_KELTHUZAD)
                        if(auto* t=playerUnit(selectTarget(Select::Random,0,200.f,true));t&&!playerHeld(t->guid,28410))holdPlayer(*t,28410,20000);
                    talk(10); // SAY_CHAIN
                    events.repeat(90000);
                    break;
                case evEnrage:doCastSelf(kBerserk,true);break;
                case evFrostboltSingle:doCastVictim(kFrostboltSingle);events.repeat(urand(2000,10000));break;
                case evFrostboltMulti:doCastSelf(kFrostboltMulti);events.repeat(urand(15000,30000));break;
                case evShadowFissure:
                    if(auto* t=playerUnit(selectTarget(Select::Random,0,100.f,true))) {
                        const float x=t->x,y=t->y,z=t->z;
                        scheduler.schedule(5000,[this,x,y,z](LocalTaskContext&){osony::carriedDamageAround(*this,x,y,z,4.f,kVoidBlast,32,99001,141000);});
                    }
                    events.repeat(25000);
                    break;
                case evFrostBlast:
                    if(const uint64_t t=selectTarget(Select::Random,0,0.f,true,raidMode(false,true)))frostBlast(t); // 4.1707 withTank RAID_MODE(false, true)
                    talk(kSayFrostBlast);events.repeat(45000);
                    break;
                case evDetonateMana: {
                    std::vector<LocalRealmPlayer*> list;
                    for(const auto& e:me().threat)if(auto* p=playerUnit(e.guid);p&&p->resourceType==LocalResourceType::Mana&&p->mana)list.push_back(p);
                    if(!list.empty()) {
                        auto* p=list[urand(0,uint32_t(list.size()-1))];
                        const uint32_t m=std::min(p->mana,p->maxMana/10);p->mana-=m;
                        if(m)osony::carriedDamageAround(*this,p->x,p->y,p->z,10.f,kManaDetonation,32,m*10,m*10);
                        talk(kSaySpecial);
                    }
                    events.repeat(30000);
                    break;
                }
                case evPhase3:
                    if(healthBelowPct(45)){talk(kSayRequestAid);events.delayEvents(5500);events.schedule(evLichKingSay,5000);break;}
                    events.repeat(1000);
                    break;
                case evLichKingSay:
                    if(auto* lk=findNearestCreature(kLichKing,500.f,true))talkBy(*lk,kSayAnswerRequest);
                    for(uint32_t i=0;i<raidMode(2u,4u);++i)events.schedule(evSummonGuardian,10000+i*5000); // 4.1707 RAID_MODE(2, 4)
                    break;
                case evSummonGuardian: {
                    static constexpr uint8_t kIdx[4]={0,1,3,4};
                    const auto& p=kPool[kIdx[urand(0,3)]];
                    if(auto* c=summon(kGuardian,p[0],p[1],p[2],p[3],kLocalSummonCorpseTimed,20000)){talkBy(*c,kEmoteGuardianAppear);attackStart(*c,victim());}
                    break;
                }
                default:break;
            }
            if(phase2&&casting())return;
        }
        if(phase2)doMeleeAttackIfReady();
    }
};

// port 16427 boss_kelthuzad_minion Northrend/Naxxramas/boss_kelthuzad.cpp
// port 16428 boss_kelthuzad_minion Northrend/Naxxramas/boss_kelthuzad.cpp
// port 16429 boss_kelthuzad_minion Northrend/Naxxramas/boss_kelthuzad.cpp
// port 16441 boss_kelthuzad_minion Northrend/Naxxramas/boss_kelthuzad.cpp
// Kel'Thuzad's minions: zone combat at the pull; the Unstoppable Abomination's Mortal Wound at 5 s (15 s) and its
// Frenzy below 35 %, the Guardian of Icecrown's Blood Tap at 15 s (15 s); action 4 (Kel'Thuzad dead) makes them not
// attackable and evade; a guardian reaching home despawns. They attack only characters and pets they see.
struct PortKelThuzadMinion : LocalCreatureAI {
    enum : uint32_t { kFrenzy=28468,kMortalWound=28467,kBloodTap=28470 };
    enum : uint32_t { evFrenzy=1,evMortalWound,evBloodTap };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();}
    void doAction(int32_t a) override {
        if(a==4){setUnitFlag(kLocalUnitFlagNonAttackable,true);setUnitFlag(kLocalUnitFlagNotSelectable,true);removeAllAuras();enterEvadeModeOf(me());}
    }
    void justEngagedWith(uint64_t) override {
        setInCombatWithZone();
        if(entry==16428){events.schedule(evFrenzy,1000);events.schedule(evMortalWound,5000);}
        else if(entry==16441)events.schedule(evBloodTap,15000);
    }
    void justReachedHome() override {if(entry==16441)despawnOrUnsummon(me());}
    void killedUnit(uint64_t who) override {naxxImmortalKill(who);} // 4.1877 boss_kelthuzad_minion KilledUnit: IMMORTAL_FAIL
    /// 4.1871 JustDied of an Unstoppable Abomination: DATA_ABOMINATION_KILLED; Just Can't Get Enough at 18 (AbominationKillCountReq).
    void justDied(uint64_t) override {
        if(entry==16428&&instanceCounter(16428,1)>=18)setInstanceCriteria(7614,7615,true);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evMortalWound:doCastVictim(kMortalWound);events.repeat(15000);break;
                case evFrenzy:if(healthBelowPct(35)){doCastSelf(kFrenzy,true);break;}events.repeat(1000);break;
                case evBloodTap:doCastVictim(kBloodTap);events.repeat(15000);break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// ================================================================ Sapphiron

// port 15989 boss_sapphiron Northrend/Naxxramas/boss_sapphiron.cpp
// Sapphiron. JustEngagedWith: every character within 80 yd in combat, Frost Aura, Berserk at 15 min (his emote),
// Cleave at 5 s (10 s), Tail Sweep at 10 s (10 s), Life Drain at 17 s (24 s), Blizzard at 17 s (8 s), the air phase at
// 45 s (45 s, the other events 35 s later, not below 11 %). Air phase: he flies to his home spot, lifts off (emote), Icebolt
// on 2 characters (a new one each time the last one's bolt lands: distance / 13 s), then Frost Breath (emote) 8.5 s later,
// 3 s on the blocks go, 1 s later he lands, 1.5 s later the ground emote and aggressive. More than 100 yd from his room's
// centre he evades. On death Sapphiron Dies.
// Deviations:
//  * The birth (hidden and not attackable until the instance's ACTION_SAPPHIRON_BIRTH): he is visible from the start.
//  * Frost Aura 28531 (refused) is carried: 1200 frost every 2 s at the characters within 100 yd.
//  * Life Drain 28542 (a custom target count) is carried at 2 random characters: 2188-2812 shadow every 3 s for 24 s,
//    each tick healing him by its damage.
//  * Blizzard (16474, trigger_periodic) is carried: a point at a random character within 40 yd (or at him) drifting at
//    random for 16 s; every 2 s Chill 28547 (3500-4501 frost) at the characters within 15 yd of it.
//  * Icebolt 28522 (refused) is carried: 7125-7876 frost at the characters within 10 yd of the bolted one, who becomes an
//    ice block (go 181247 at their spot) until the landing. Frost Breath 28524 (spell_sapphiron_frost_explosion) is
//    carried: 112500-187501 frost at every character in the room that is not a block and has no block within 10 yd of it
//    lying within 2 yd of the line from him to them. Flying is not shown.
struct PortSapphiron : LocalBossAI {
    enum : uint32_t { kCleave=19983,kTailSweep=55697,kBerserk=26662,kDies=29357,kFrostAuraCarried=28531,kLifeDrainCarried=28542,
                      kChill=28547,kIceboltCarried=28522,kFrostBreathCarried=28524,kIceBlock=181247 };
    enum : uint8_t { kEmoteAir=0,kEmoteGround=1,kEmoteBreath=2,kEmoteEnrage=3 };
    enum : uint32_t { evBerserk=1,evCleave,evTailSweep,evLifeDrain,evBlizzard,evFlightStart,evLiftoff,evIcebolt,evBreath,evExplosion,
                      evStartLand,evLand,evGround,evHundredClub };
    struct Blizzard { float x,y,z; uint32_t msLeft,tickMs; };
    std::vector<Blizzard> blizzards;
    std::vector<uint64_t> blocks;
    uint64_t current=0;
    uint8_t icebolts=0;
    uint32_t auraMs=2000;
    bool flying=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        blizzards.clear();blocks.clear();current=0;icebolts=0;flying=false;setReactState(2);LocalBossAI::reset();
        if(!engaged()&&!self->dead)setInstanceCriteria(7567,7568,true); // 4.1871 NOT_STARTED: _sapphironAchievement = true
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        for(auto* p:osony::instancePlayers(*this))if(naxx2::near(*p,me().x,me().y,me().z,80.f))addThreat(p->guid,0);
        auraMs=2000;
        events.schedule(evBerserk,900000);events.schedule(evCleave,5000);events.schedule(evTailSweep,10000);
        events.schedule(evLifeDrain,17000);events.schedule(evBlizzard,17000);events.schedule(evFlightStart,45000);
        events.schedule(evHundredClub,5000); // 4.1871 EVENT_HUNDRED_CLUB
    }
    void justDied(uint64_t k) override {LocalBossAI::justDied(k);doCastSelf(kDies,true);}
    void movementInform(uint32_t type,uint32_t id) override {if(type==kLocalMotionPoint&&id==1)events.schedule(evLiftoff,500);}
    bool blocked(const LocalRealmPlayer& p) {
        for(const auto b:blocks) {
            if(b==p.guid)return true;
            auto* q=playerUnit(b);if(!q)continue;
            if(distance2(q->x,q->y,q->z,p.x,p.y,p.z)<=100.f&&osony::segmentDistance2d(q->x,q->y,me().x,me().y,p.x,p.y)<=2.f)return true;
        }
        return false;
    }
    void updateAI(uint32_t diff) override {
        if(engaged()&&distance2(me().x,me().y,me().z,3523.5f,-5235.3f,137.6f)>100.f*100.f){enterEvadeModeOf(me());return;}
        if(!updateVictim())return;
        if(auraMs<=diff){auraMs=2000;osony::carriedDamageAround(*this,me().x,me().y,me().z,100.f,kFrostAuraCarried,16,1200,1200);}
        else auraMs-=diff;
        for(auto it=blizzards.begin();it!=blizzards.end();) {
            if(it->msLeft<=diff){it=blizzards.erase(it);continue;}
            it->msLeft-=diff;
            if(it->tickMs<=diff) {
                it->tickMs=2000;
                const float a=float(urand(0,359))*float(M_PI)/180.f;it->x+=std::cos(a)*3.f;it->y+=std::sin(a)*3.f;
                osony::carriedDamageAround(*this,it->x,it->y,it->z,15.f,kChill,16,3500,4501);
            } else it->tickMs-=diff;
            ++it;
        }
        scheduler.update(diff);
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evBerserk:talk(kEmoteEnrage);doCastSelf(kBerserk,true);break;
                case evCleave:doCastVictim(kCleave);events.repeat(10000);break;
                case evTailSweep:doCastSelf(kTailSweep);events.repeat(10000);break;
                case evHundredClub: { // 4.1871 a character of the map above 100 frost resistance: DATA_HUNDRED_CLUB, The Hundred Club fails
                    bool failed=false;
                    for(auto* p:osony::instancePlayers(*this))if(localPlayerResistances(*p,*g.content)[3]>100){failed=true;break;}
                    if(failed)setInstanceCriteria(7567,7568,false);else events.repeat(5000);
                    break;
                }
                case evLifeDrain: {
                    auto list=osony::instancePlayers(*this);
                    for(uint32_t n=0;n<raidMode(2u,5u)&&!list.empty();++n) { // 4.1637 SPELLVALUE_MAX_TARGETS RAID_MODE(2, 5)
                        const uint32_t i=urand(0,uint32_t(list.size()-1));const uint64_t t=list[i]->guid;list.erase(list.begin()+i);
                        for(uint32_t k=1;k<=8;++k)scheduler.schedule(3000*k,[this,t](LocalTaskContext&){
                            if(auto* p=playerUnit(t);p&&!p->dead) {
                                const uint32_t d=urand(2188,2812);osony::carriedDamage(*this,*p,kLifeDrainCarried,32,d,d);
                                me().health=std::min(me().maxHealth,me().health+d);
                            }
                        });
                    }
                    events.repeat(24000);
                    break;
                }
                case evBlizzard: {
                    auto* t=playerUnit(selectTarget(Select::Random,0,40.f,true));
                    blizzards.push_back({t?t->x:me().x,t?t->y:me().y,t?t->z:me().z,16000,2000});
                    events.repeat(raidMode(8000u,6500u)); // 4.1637 RAID_MODE(8000ms, 6500ms)
                    break;
                }
                case evFlightStart:
                    if(healthBelowPct(11))break;
                    events.repeat(45000);events.delayEvents(35000);
                    setReactState(0);flying=true;
                    movePoint(1,me().homeX,me().homeY,me().homeZ);
                    break;
                case evLiftoff:talk(kEmoteAir);stopMoving();current=0;icebolts=raidMode<uint8_t>(2,3);events.schedule(evIcebolt,3000);break; // 4.1637 RAID_MODE(2, 3)
                case evIcebolt: {
                    if(current)if(auto* p=playerUnit(current))summonGameObject(kIceBlock,p->x,p->y,p->z,p->orientation,20000);
                    std::vector<LocalRealmPlayer*> list;
                    for(const auto& e:me().threat)if(auto* p=playerUnit(e.guid);p&&!p->dead&&std::find(blocks.begin(),blocks.end(),p->guid)==blocks.end())list.push_back(p);
                    if(!list.empty()&&icebolts) {
                        auto* p=list[urand(0,uint32_t(list.size()-1))];
                        osony::carriedDamageAround(*this,p->x,p->y,p->z,10.f,kIceboltCarried,16,7125,7876);
                        blocks.push_back(p->guid);current=p->guid;--icebolts;
                        events.schedule(evIcebolt,1000*std::max<uint32_t>(1,uint32_t(std::sqrt(distance2(me().x,me().y,me().z,p->x,p->y,p->z))/13.f)));
                    } else events.schedule(evBreath,1000);
                    break;
                }
                case evBreath:current=0;talk(kEmoteBreath);events.schedule(evExplosion,8500);break;
                case evExplosion:
                    for(auto* p:osony::instancePlayers(*this))
                        if(naxx2::near(*p,me().x,me().y,me().z,100.f)&&!blocked(*p))osony::carriedDamage(*this,*p,kFrostBreathCarried,16,112500,187501);
                    events.schedule(evStartLand,3000);
                    break;
                case evStartLand:blocks.clear();events.schedule(evLand,1000);break;
                case evLand:flying=false;events.schedule(evGround,1500);break;
                case evGround:talk(kEmoteGround);setReactState(2);setInCombatWithZone();break;
                default:break;
            }
            if(casting())return;
        }
        if(!flying)doMeleeAttackIfReady();
    }
};

// ================================================================ Thaddius

// port 15928 boss_thaddius Northrend/Naxxramas/boss_thaddius.cpp
// Thaddius. Reset: not attackable, Stalagg and Feugen summoned at their platforms, the two Tesla Coils (16218) summoned
// above them; 1 s later his spawn stun. JustEngagedWith (Stalagg or Feugen pulled): zone combat for both. When one of them
// "dies" the other must follow within 5 s, else both are restored; when both are down, 12 s later the coils overload (their
// emote) and Stalagg and Feugen die; 750 ms later his init (the coils go), 1 s later his aggro line, attackable: Chain
// Lightning at 14 s (15 s), Polarity Shift at 20 s (30 s), Ball Lightning allowed from 5 s on at the top of his threat list
// while no character is in his melee range, Berserk at 6 min. A slay and a death line.
// Deviations:
//  * Polarity Shift 28089 (spell_thaddius_polarity_shift) is carried: every character in the room gets a random positive
//    or negative charge; every 5 s each charged character deals Positive / Negative Charge (4500 nature) to every other
//    character within 13 yd with the opposite charge (spell_thaddius_pos_neg_charge); the same-charge damage buff stacks
//    (29659 / 29660) and the charge auras are not shown.
//  * The coils' Stalagg / Feugen chain visuals and Shock Visual are not cast; the spawn stun is the not-attackable flag.
struct PortThaddius : LocalBossAI {
    enum : uint32_t { kChainLightning=28167,kBallLightning=28299,kBerserk=27680,kChargeCarried=28062,kStalagg=15929,kFeugen=15930,kCoil=16218 };
    enum : uint8_t { kSayAggro=1,kSaySlay=2,kSayDeath=4,kEmoteTeslaOverload=1 };
    enum : uint32_t { evInit=1,evEnterCombat,evChainLightning,evPolarityShift,evAllowBall,evBerserk };
    uint32_t summonMs=0,reviveMs=0,chargeMs=5000;
    bool ballEnabled=false,awake=false;
    std::map<uint64_t,int8_t> charge;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        despawnSummons();events.reset();charge.clear();
        setUnitFlag(kLocalUnitFlagNonAttackable,true);setCombatMovement(false);setReactState(0);
        setInstanceCriteria(7604,7605,true); // 4.1871 SetBossState(BOSS_THADDIUS, NOT_STARTED): _thaddiusAchievement = true
        summonMs=0;reviveMs=0;ballEnabled=false;awake=false;
        summon(kStalagg,3450.45f,-2931.42f,312.091f,5.49779f,kLocalSummonManual,0);
        summon(kFeugen,3508.14f,-2988.65f,312.092f,2.37365f,kLocalSummonManual,0);
        summon(kCoil,3527.34f,-2951.56f,318.75f,0.f,kLocalSummonManual,0);
        summon(kCoil,3487.04f,-2911.68f,318.75f,0.f,kLocalSummonManual,0);
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void doAction(int32_t a) override {
        if(a!=2)return;
        if(summonMs){summonMs=0;reviveMs=1;return;}
        summonMs=1;
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSaySlay);}
    void justDied(uint64_t k) override {LocalBossAI::justDied(k);talk(kSayDeath);charge.clear();}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();setInCombatWithZone();
        for(const auto id:summons)if(auto* m=g.npc(id);m&&(m->entry==kStalagg||m->entry==kFeugen))doZoneInCombat(m);
    }
    bool anyInMelee() {for(const auto& e:me().threat)if(auto* p=playerUnit(e.guid);p&&withinMeleeRange(p->guid))return true;return false;}
    void polarityShift() {
        for(auto* p:osony::instancePlayers(*this))if(naxx2::near(*p,me().x,me().y,me().z,100.f))charge[p->guid]=urand(0,1)?1:-1;
    }
    void chargeTick() {
        for(const auto& [a,ca]:charge) {
            auto* pa=playerUnit(a);if(!pa||pa->dead)continue;
            for(const auto& [b,cb]:charge) {
                if(a==b||ca==cb)continue;
                auto* pb=playerUnit(b);if(!pb||pb->dead||!naxx2::near(*pb,pa->x,pa->y,pa->z,13.f))continue;
                osony::carriedDamage(*this,*pb,kChargeCarried,8,4500,4500);
                setInstanceCriteria(7604,7605,false); // 4.1871 spell_thaddius_pos_neg_charge on a player: DATA_CHARGES_CROSSED (Shocking!)
            }
        }
    }
    void updateAI(uint32_t diff) override {
        if(reviveMs) {
            reviveMs+=diff;
            if(reviveMs>=12000) {
                for(const auto id:summons)if(auto* m=g.npc(id);m&&!m->dead) {
                    if(m->entry==kCoil)talkBy(*m,kEmoteTeslaOverload);
                    else if(m->entry==kStalagg||m->entry==kFeugen){m->health=1;g.npcKillSelf(*m,players());}
                }
                reviveMs=0;events.schedule(evInit,750);
            }
        }
        if(!updateVictim()&&!awake){events.update(diff);if(const uint32_t id=events.execute())execute(id);return;}
        if(summonMs) {
            summonMs+=diff;
            if(summonMs>=5000){for(const auto id:summons)if(auto* m=g.npc(id);m&&!m->dead&&m->entry!=kCoil)doActionOf(*m,3);summonMs=0;}
        }
        if(!awake){events.update(diff);while(const uint32_t id=events.execute())execute(id);return;}
        if(!charge.empty()){if(chargeMs<=diff){chargeMs=5000;chargeTick();}else chargeMs-=diff;}
        events.update(diff);
        while(const uint32_t id=events.execute())execute(id);
        if(anyInMelee())doMeleeAttackIfReady();
        else if(ballEnabled&&!casting())if(const uint64_t t=selectTarget(Select::MaxThreat))doCast(t,kBallLightning);
    }
    void execute(uint32_t id) {
        switch(id) {
            case evInit:
                removeAllAuras();
                for(const auto id_:summons)if(auto* m=g.npc(id_);m&&!m->dead&&m->entry==kCoil){m->health=1;g.npcKillSelf(*m,players());}
                events.schedule(evEnterCombat,1000);
                break;
            case evEnterCombat:
                talk(kSayAggro);awake=true;setReactState(2);setUnitFlag(kLocalUnitFlagNonAttackable,false);setCombatMovement(true);
                setInCombatWithZone();
                events.schedule(evChainLightning,14000);events.schedule(evPolarityShift,20000);events.schedule(evAllowBall,5000);
                events.schedule(evBerserk,360000);
                break;
            case evChainLightning:
                if(casting()){events.repeat(1000);ballEnabled=false;break;}
                doCastVictim(kChainLightning);events.schedule(evAllowBall,1000);events.repeat(15000);
                break;
            case evPolarityShift:
                if(casting()){events.repeat(1000);ballEnabled=false;break;}
                polarityShift();chargeMs=5000;events.schedule(evAllowBall,3000);events.repeat(30000);
                break;
            case evAllowBall:ballEnabled=true;break;
            case evBerserk:doCastSelf(kBerserk,true);break;
            default:break;
        }
    }
};

// port 15929 boss_thaddius_summon Northrend/Naxxramas/boss_thaddius.cpp
// port 15930 boss_thaddius_summon Northrend/Naxxramas/boss_thaddius.cpp
// Stalagg and Feugen. JustEngagedWith: zone combat, Stalagg's Power Surge at 10 s (Feugen's Static Field at 5 s), the
// coil distance check at 5 s, Thaddius attacking the puller. A lethal hit is a feign death (their death line and emote,
// passive, rooted, no damage taken) reported to Thaddius (action 2); action 3 restores them (full health, their revive
// emote, zone combat). Power Surge every 19.5 s, Static Field every 3 s; farther than 60 yd from their coil the coil's
// link breaks (its emote) and it shocks a random character (Shock, every 1 s while broken).
// Deviation: Magnetic Pull 28337 (the tank swap Stalagg starts every 20 s through both summons' synchronised casts) is
// not cast.
struct PortThaddiusSummon : LocalCreatureAI {
    enum : uint32_t { kPowerSurge=54529,kStaticField=28135,kShock=28099,kThaddius=15928,kCoil=16218 };
    enum : uint8_t { kSayAggro=0,kSaySlay=1,kSayDeath=2,kEmoteDeath=3,kEmoteRevive=4,kEmoteLinkBreaks=0 };
    enum : uint32_t { evPowerSurge=1,evStaticField,evCheckDistance };
    bool feign=false;
    PortThaddiusSummon(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n){setBoundary(9);} // P16 SetBoundary(GetBossBoundary(BOSS_THADDIUS 9))
    bool stalagg() const {return entry==15929;}
    LocalRealmNpc* coil() {return findNearestCreature(kCoil,150.f,true);}
    void reset() override {feign=false;events.reset();setReactState(2);setCombatMovement(true);setUnitFlag(kLocalUnitFlagNotSelectable,false);}
    void justEngagedWith(uint64_t who) override {
        setInCombatWithZone();
        if(stalagg()){events.schedule(evPowerSurge,10000);talk(kSayAggro);}
        else{events.schedule(evStaticField,5000);talk(kSayAggro);}
        events.schedule(evCheckDistance,5000);
        if(auto* t=findNearestCreature(kThaddius,300.f,true))attackStart(*t,who);
    }
    void doAction(int32_t a) override {
        if(a!=3)return;
        if(feign) {
            feign=false;me().health=me().maxHealth;setReactState(2);setCombatMovement(true);setUnitFlag(kLocalUnitFlagNotSelectable,false);
            talk(kEmoteRevive);setInCombatWithZone();
        } else {me().health=me().maxHealth;resetAllThreat();}
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(damage<me().health){LocalCreatureAI::damageTaken(attacker,damage);return;}
        if(feign){damage=0;return;}
        feign=true;damage=me().health-1;
        talk(kSayDeath);talk(kEmoteDeath);
        if(auto* t=findNearestCreature(kThaddius,300.f,true))doActionOf(*t,2);
        setUnitFlag(kLocalUnitFlagNotSelectable,true);removeAllAuras();setReactState(0);setCombatMovement(false);stopMoving();
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v)&&!urand(0,2))talk(kSaySlay);}
    void updateAI(uint32_t diff) override {
        if(feign||!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evPowerSurge:doCastSelf(kPowerSurge);events.repeat(19500);break;
                case evStaticField:doCastSelf(kStaticField);events.repeat(3000);break;
                case evCheckDistance:
                    if(auto* c=coil();c&&distance2(c->x,c->y,c->z,me().x,me().y,me().z)>60.f*60.f) {
                        talkBy(*c,kEmoteLinkBreaks);
                        if(auto* p=naxx2::randomPlayer(*this,c->x,c->y,c->z,0.f))castSpellBy(*c,p->guid,kShock,true);
                        events.repeat(1000);
                    } else events.repeat(1000);
                    break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 16218 npc_tesla Northrend/Naxxramas/boss_thaddius.cpp
// Tesla Coil: passive, rooted and flying, it never attacks (npc_tesla is a PassiveAI); Thaddius' and the summons'
// ports drive its emotes and its Shock.
struct PortTeslaCoil : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);setCombatMovement(false);}
    void updateAI(uint32_t) override {}
};
