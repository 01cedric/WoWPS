// boss ports: the Forge of Souls (map 632: boss_bronjahm with npc_fos_corrupted_soul_fragment, boss_devourer_of_souls)
// and the Pit of Saron (map 658: boss_garfrost, boss_ick, boss_krick), AzerothCore 4e80596 Northrend/FrozenHalls. The
// encounter states are the generated instance tables; the instances' intro and outro escorts (Jaina / Sylvanas, the
// leaders' part of the Krick outro) are not ported (see the deviations), and Scourgelord Tyrannus is not ported at all.
// the Tyrannus event speaker (Krick's outro, the ambushes on the way to the tunnel) is: see PortTyrannusEvents.
//
// Spells the generator refuses are carried by the ports, each named where it is (osony::carriedDamage: the spell's school
// and its Spell.dbc base points and die sides), with no aura, stun, knockback or visual of its own. Timings are normal mode.

// ================================================================ the Forge of Souls

// port 36497 boss_bronjahm Northrend/FrozenHalls/ForgeOfSouls/boss_bronjahm.cpp
// Bronjahm. JustEngagedWith: his aggro line; Shadow Bolt at 2 s (2 s, only while his victim is out of melee range),
// Magic's Bane at 5-10 s (10-15 s), Corrupt Soul at 14-20 s (20-25 s, his line). At 35 % he stops moving and teleports to
// the forge's centre, Corrupt Soul stops, the other events wait 6 s and Fear starts at 8-14 s (8-12 s, one character within
// 10 yd); after the teleport his Soulstorm line and Soulstorm. A slay and a death line.
// Deviations:
//  * Soulstorm Channel (69008, out of combat) and the soulstorm visuals are not cast.
//  * Magic's Bane 68793 (its spell script adds a mana burn) is carried as its damage: 2500 at his victim, a mana user half its
//    maximum mana more (at most 10000, heroic 15000; 4.1707); no mana is burned.
//  * Corrupt Soul 68839 (a C++ special case) is carried: 4 s after it lands a Corrupted Soul Fragment (36535) appears at
//    the character, which walks to him (see its port).
//  * Teleport 68988 is a near teleport to its spell_target_position point (5297.33, 2506.3, 686.069).
//  * Soulstorm 68872 (refused) is carried: for 6 s, every 500 ms, 1000 shadow at every character more than 10 yd from him
//    (68921 through spell_bronjahm_soulstorm_targeting); its slow is not applied.
struct PortBronjahm : LocalBossAI {
    enum : uint32_t { kShadowBolt=70043,kFear=68950,kMagicsBaneCarried=68793,kSoulstormCarried=68921,kFragment=36535 };
    enum : uint8_t { kSayAggro=0,kSaySlay=1,kSayDeath=2,kSaySoulStorm=3,kSayCorruptSoul=4 };
    enum : uint32_t { evShadowBolt=1,evFear,evMagicsBane,evCorruptSoul,evStartSoulstorm };
    bool rooted=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {rooted=false;setCombatMovement(true);LocalBossAI::reset();}
    /// 4.1899 instance_forge_of_souls' ACHIEV_CRITERIA_SOUL_POWER (12752): at least 4 living Corrupted Soul Fragments within
    /// 200 yd of him, kept current for his kill credit.
    void soulPower() {
        uint32_t n=0;
        for(const uint64_t id:summons)if(auto* f=g.npc(id);f&&f->entry==kFragment&&!f->dead&&!f->npcUnsummoned&&distanceTo(id)<=200.f)++n;
        setInstanceCriteria(12752,0,n>=4);
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);
        events.reschedule(evShadowBolt,2000);events.reschedule(evMagicsBane,urand(5000,10000));events.reschedule(evCorruptSoul,urand(14000,20000));
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(!rooted&&healthBelowPctDamaged(35,damage)) {
            rooted=true;setCombatMovement(false);stopMoving();
            nearTeleportTo(5297.33f,2506.3f,686.069f,me().orientation);
            events.cancel(evCorruptSoul);events.delayEvents(6000);
            events.reschedule(evFear,urand(8000,14000));events.reschedule(evStartSoulstorm,1);
        }
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);setReactStateOf(s);}
    static void setReactStateOf(LocalRealmNpc& s){s.npcReactState=0;}
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSaySlay);}
    void justDied(uint64_t k) override {soulPower();LocalBossAI::justDied(k);talk(kSayDeath);}
    void enterEvadeMode() override {setCombatMovement(true);LocalBossAI::enterEvadeMode();}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        soulPower();
        scheduler.update(diff);
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evShadowBolt:if(victim()&&!withinMeleeRange(victim()))doCastVictim(kShadowBolt);events.repeat(2000);break;
                case evFear:if(const uint64_t t=selectTarget(Select::Random,0,10.f,true))doCast(t,kFear);events.repeat(urand(8000,12000));break;
                case evMagicsBane:
                    if(auto* p=playerUnit(victim())) {
                        // spell_bronjahm_magic_bane: a mana user takes half its maximum mana more, at most GetSpawnMode() == 1 ? 15000 : 10000
                        uint32_t d=2500;
                        if(p->resourceType==LocalResourceType::Mana)d=std::min<uint32_t>(dungeonMode(10000u,15000u),d+p->maxMana/2);
                        osony::carriedDamage(*this,*p,kMagicsBaneCarried,1,d,d);
                    }
                    events.repeat(urand(10000,15000));break;
                case evCorruptSoul:
                    if(const uint64_t t=selectTarget(Select::Random,0,100.f,true)) {
                        talk(kSayCorruptSoul);
                        scheduler.schedule(4000,[this,t](LocalTaskContext&){if(auto* p=playerUnit(t))summon(kFragment,p->x,p->y,p->z,0.f,kLocalSummonManual,0);});
                    }
                    events.repeat(urand(20000,25000));
                    break;
                case evStartSoulstorm:
                    talk(kSaySoulStorm);
                    for(uint32_t i=1;i<=12;++i)scheduler.schedule(500*i,[this](LocalTaskContext&){
                        for(auto* p:osony::instancePlayers(*this))
                            if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)>100.f)osony::carriedDamage(*this,*p,kSoulstormCarried,32,1000,1000);
                    });
                    break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 36535 npc_fos_corrupted_soul_fragment Northrend/FrozenHalls/ForgeOfSouls/boss_bronjahm.cpp
// Corrupted Soul Fragment: NullCreatureAI walking to Bronjahm every second; within 2 yd of him it casts Consume Soul
// on him and despawns. Deviation: Consume Soul 68861 (a script effect casting 68858, a 120000 heal, refused) is carried as
// that heal on Bronjahm.
struct PortCorruptedSoulFragment : LocalCreatureAI {
    enum : uint32_t { kBronjahm=36497 };
    uint32_t moveMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {moveMs=0;setReactState(0);}
    void updateAI(uint32_t diff) override {
        auto* b=findNearestCreature(kBronjahm,200.f,true);if(!b)return;
        const float dx=b->x-me().x,dy=b->y-me().y;
        if(dx*dx+dy*dy<=4.f){b->health=std::min(b->maxHealth,b->health+120000);despawnOrUnsummon(me());return;}
        if(moveMs<=diff){moveMs=1000;movePoint(0,b->x,b->y,b->z);}else moveMs-=diff;
    }
};

// port 36502 boss_devourer_of_souls Northrend/FrozenHalls/ForgeOfSouls/boss_devourer_of_souls.cpp
// Devourer of Souls. JustEngagedWith: his aggro line; Phantom Blast at 5 s (5 s), Mirrored Soul at 9 s (20-30 s, his
// emote), Well of Souls at 6-8 s (25-30 s), Unleashed Souls at 18-20 s (30-40 s, his line and emote), Wailing Souls at 65 s
// (80 s, his line and emote). While a character on quest 24476 / 24560 (Tempering the Blade) is in the instance and no
// Crucible of Souls is near, a Crucible of Souls (37094) is summoned at (5672.29, 2520.69, 713.44). His slay line by face,
// his death line. He attacks only characters above z 706.5.
// Deviations:
//  * Mirrored Soul 69051 (a C++ special case) is carried: for 8 s, 45 % of the damage he takes is dealt to the soul's
//    target as shadow.
//  * Well of Souls 68820 (refused) is carried: a Well of Souls (36536) at the character's spot for 20 s, Well of Souls
//    68863 (2925-3076 shadow) every second at the characters within 4 yd of it.
//  * Unleashed Souls 68939 (refused) is carried: for 5 s an Unleashed Soul (36595) every 250 ms at a random point within
//    45 yd of him, each attacking the nearest character within 100 yd; he does not swing during it.
//  * Wailing Souls 68899 (a C++ special case) is carried: he roots and faces a random character, and for 30 ticks of
//    500 ms turns a quarter circle (in a random direction) casting Wailing Souls 68873 (his front cone) each tick, then
//    he resumes. The face models (anger / sorrow / desire) are not switched: his slay line is the anger one.
struct PortDevourerOfSouls : LocalBossAI {
    enum : uint32_t { kPhantomBlast=68982,kWailingSoulsDamage=68873,kWellCarried=68863,kWell=36536,kUnleashedSoul=36595,kCrucible=37094 };
    /// 4.1900 Wailing Souls 68873: SPELL_ATTR0_CU_CONE_LINE (spell_custom_attr since 2026_06_11_02) - Position::HasInLine: a
    /// character in his front half within 100 yd whose distance from his facing line is under its combat reach plus his:
    /// 4876-5126 shadow. Carried (the decoder has no line).
    void wailingSouls() {
        const float width=kLocalDefaultCombatReach+localCreatureCombatReach(g.content->npc(me().entry));
        for(auto* p:players()) {
            if(!p||p->dead||!p->health||p->mapId!=me().mapId||p->instanceId!=me().instanceId)continue;
            const float dx=p->x-me().x,dy=p->y-me().y,d=std::sqrt(dx*dx+dy*dy);
            if(d>100.f)continue;
            float rel=std::atan2(dy,dx)-me().orientation;
            while(rel>float(M_PI))rel-=2.f*float(M_PI);
            while(rel<-float(M_PI))rel+=2.f*float(M_PI);
            if(std::fabs(rel)>float(M_PI)/2.f||std::fabs(std::sin(rel))*d>=width)continue;
            osony::carriedDamage(*this,*p,kWailingSoulsDamage,32,4876,5126);
        }
    }
    enum : uint8_t { kSayAggro=0,kSayAngerSlay=1,kSayDeath=4,kEmoteMirroredSoul=5,kEmoteUnleashSoul=6,kSayUnleashSoul=7,
                     kEmoteWailingSoul=8,kSayWailingSoul=9 };
    enum : uint32_t { evPhantomBlast=1,evMirroredSoul,evWellOfSouls,evUnleashedSouls,evWailingSouls };
    uint64_t mirrored=0;
    uint32_t mirroredMs=0,wailTicks=0,wailMs=0,unleashMs=0;
    bool achievementCompleted=true; // 4.1899 AchievementCompleted (Three Faced, ACHIEV_CRITERIA_THREE_FACED 12976)
    float wailDir=1.f;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        mirrored=0;mirroredMs=0;wailTicks=0;unleashMs=0;setCombatMovement(true);setReactState(2);LocalBossAI::reset();
        achievementCompleted=true;setInstanceCriteria(12976,0,true);
    }
    uint32_t getData(uint32_t id) override {return id==1&&achievementCompleted?1u:0u;}
    /// SpellHitTarget: a heroic Phantom Blast (70322) landing ends Three Faced.
    void spellHitTarget(uint64_t,uint32_t spell) override {
        if(spell==70322u||(spell==kPhantomBlast&&isHeroic())){achievementCompleted=false;setInstanceCriteria(12976,0,false);}
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);
        events.reschedule(evPhantomBlast,5000);events.reschedule(evMirroredSoul,9000);events.reschedule(evWellOfSouls,urand(6000,8000));
        events.reschedule(evUnleashedSouls,urand(18000,20000));events.reschedule(evWailingSouls,65000);
        if(!findNearestCreature(kCrucible,100.f,true))
            for(auto* p:osony::instancePlayers(*this))
                if(localQuestIncomplete(*p,24476)||localQuestIncomplete(*p,24560)){summon(kCrucible,5672.29f,2520.69f,713.44f,0.96f,kLocalSummonManual,0);break;}
    }
    void justSummoned(LocalRealmNpc& s) override {
        if(s.entry!=kCrucible)summons.push_back(s.guid);
        if(s.entry==kUnleashedSoul) {
            LocalRealmPlayer* best=nullptr;float bd=100.f*100.f;
            for(auto* p:osony::instancePlayers(*this)){const float d=distance2(p->x,p->y,p->z,s.x,s.y,s.z);if(d<=bd){bd=d;best=p;}}
            if(best){attackStart(s,best->guid);addThreatOf(s,best->guid);}
        }
    }
    void addThreatOf(LocalRealmNpc& s,uint64_t p){g.addThreat(s,p,100000);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(mirrored&&mirroredMs)if(auto* p=playerUnit(mirrored);p&&!p->dead){const uint32_t d=damage*45/100;if(d)osony::carriedDamage(*this,*p,69051,32,d,d);}
        LocalBossAI::damageTaken(attacker,damage);
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSayAngerSlay);}
    void justDied(uint64_t k) override {LocalBossAI::justDied(k);talk(kSayDeath);}
    void enterEvadeMode() override {setCombatMovement(true);LocalBossAI::enterEvadeMode();}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(mirroredMs){mirroredMs=mirroredMs>diff?mirroredMs-diff:0;if(!mirroredMs)mirrored=0;}
        scheduler.update(diff);
        if(wailTicks) {
            if(wailMs>diff){wailMs-=diff;return;}
            wailMs=500;
            if(wailTicks>3) {
                setFacing(me().orientation+wailDir*2.f*float(M_PI)/120.f);
                wailingSouls();
            }
            if(--wailTicks==0){setCombatMovement(true);setReactState(2);}
            return;
        }
        if(unleashMs) {
            const uint32_t before=unleashMs;unleashMs=unleashMs>diff?unleashMs-diff:0;
            for(uint32_t t=before;t>unleashMs;t=t>250?t-250:0) {
                const float a=float(urand(0,359))*float(M_PI)/180.f,d=float(urand(0,45));
                summon(kUnleashedSoul,me().x+std::cos(a)*d,me().y+std::sin(a)*d,me().z,0.f,kLocalSummonCorpseTimed,5000);
                if(t<250)break;
            }
            events.update(diff);
            return;
        }
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evPhantomBlast:doCastVictim(kPhantomBlast);events.repeat(5000);break;
                case evMirroredSoul:
                    if(const uint64_t t=selectTarget(Select::Random,0,90.f,true)){mirrored=t;mirroredMs=8000;talk(kEmoteMirroredSoul);}
                    events.repeat(urand(20000,30000));
                    break;
                case evWellOfSouls:
                    if(auto* p=playerUnit(selectTarget(Select::Random,0,40.f,true))) {
                        const float x=p->x,y=p->y,z=p->z;
                        summon(kWell,x,y,z,0.f,kLocalSummonTimed,20000);
                        for(uint32_t i=1;i<=20;++i)scheduler.schedule(1000*i,[this,x,y,z](LocalTaskContext&){osony::carriedDamageAround(*this,x,y,z,4.f,kWellCarried,32,2925,3076);});
                    }
                    events.repeat(urand(25000,30000));events.delayEventsToMax(4000,0);
                    break;
                case evUnleashedSouls:
                    talk(kSayUnleashSoul);talk(kEmoteUnleashSoul);unleashMs=5000;
                    events.repeat(urand(30000,40000));events.delayEventsToMax(5000,0);
                    break;
                case evWailingSouls:
                    talk(kSayWailingSoul);talk(kEmoteWailingSoul);
                    if(auto* p=playerUnit(selectTarget(Select::Random,0,0.f,true))) {
                        setCombatMovement(false);stopMoving();setReactState(0);
                        setFacing(std::atan2(p->y-me().y,p->x-me().x));
                        wailDir=urand(0,1)?1.f:-1.f;wailTicks=33;wailMs=3000; // the 3 s cast, then the ticks
                    }
                    events.repeat(80000);events.delayEventsToMax(20000,0);
                    break;
                default:break;
            }
            if(casting()||wailTicks||unleashMs)return;
        }
        doMeleeAttackIfReady();
    }
};

// ================================================================ the Pit of Saron

// port 36494 boss_garfrost Northrend/FrozenHalls/PitOfSaron/boss_forgemaster_garfrost.cpp
// Forgemaster Garfrost. JustEngagedWith: Permafrost, his aggro line, zone combat, Throw Saronite at 5-7.5 s (12.5-20 s,
// his whisper to the target). At 66 % and 33 % he stops, casts Thundering Stomp, waits 8 s, jumps to the north / south
// forge and forges his blade (Chilling Wave at 10 s, 40 s) / mace (Deep Freeze at 10 s, 35 s), with his line. When his
// victim leaves his room (x 600-770, y -270 - -137, z 514-550) he heals to full and evades. A slay and a death line.
// Deviations:
//  * Permafrost 70326 (refused) is carried: every 2 s Permafrost 68786 (200 frost) at the characters within 50 yd that no
//    saronite boulder (go 196485) within 5 yd shelters from him; its slow is not applied. 4.1899 its stacks are counted (3 s
//    each): a heroic tick at a character already at 10 ends Doesn't Go to Eleven (spell_garfrost_permafrost's SetData(1)).
//  * Throw Saronite 68788 (refused; its boulder object is refused too) is carried: 3500 physical at the characters within
//    5 yd of the target point, and a saronite boulder (go 196485) left there; his boulder-hit line once per throw.
//  * Forge Blade 68774 / Forge Mace 68785 (refused) are not cast: the forging is his weapon equipment only, without
//    their damage buffs. The jumps are near teleports to the forges.
//  * Deep Freeze 70381 (refused) is carried: 4000 frost at his victim (70380), the stun is not applied.
struct PortGarfrost : LocalBossAI {
    enum : uint32_t { kThunderingStomp=68771,kChillingWave=68778,kPermafrostCarried=68786,kSaroniteCarried=68789,kDeepFreezeCarried=70380,
                      kSaroniteRock=196485 };
    enum : uint8_t { kSayAggro=0,kSayHp66=1,kSayHp33=2,kSayDeath=3,kSaySlay=4,kSayBoulderHit=5,kWhisperBoulder=6,kEmoteDeepFreeze=7 };
    enum : uint32_t { evThrowSaronite=1,evJump,evChillingWave,evDeepFreeze };
    uint8_t phase=0;
    bool canSayBoulderHit=true;
    uint32_t permafrostMs=2000;
    std::vector<std::array<float,3>> boulders;
    std::unordered_map<uint64_t,std::pair<uint8_t,uint32_t>> permafrost; // 4.1899 the Permafrost stacks (70336, 3 s) and their ms left
    using LocalBossAI::LocalBossAI;
    void reset() override {
        phase=0;canSayBoulderHit=true;boulders.clear();permafrost.clear();setReactState(2);setCombatMovement(true);LocalBossAI::reset();
        setInstanceCriteria(12993,0,true); // SetData(DATA_GARFROST, NOT_STARTED): bAchievEleven = true (Doesn't Go to Eleven)
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);doZoneInCombat();permafrostMs=2000;
        events.reschedule(evThrowSaronite,urand(5000,7500));
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if((phase==0&&!healthAbovePct(66))||(phase==1&&!healthAbovePct(33))) {
            if(phase==1)events.cancel(evChillingWave);
            ++phase;setReactState(0);
            events.delayEvents(8000);doCastSelf(kThunderingStomp);events.reschedule(evJump,1250);
        }
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSaySlay);}
    void justDied(uint64_t k) override {LocalBossAI::justDied(k);talk(kSayDeath);}
    bool sheltered(const LocalRealmPlayer& p) {
        for(const auto& b:boulders)
            if(distance2(b[0],b[1],b[2],p.x,p.y,p.z)<=25.f&&osony::segmentDistance2d(b[0],b[1],me().x,me().y,p.x,p.y)<=2.f)return true;
        return false;
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        float vx,vy,vz;
        if(unitPosition(victim(),vx,vy,vz)&&(vx<600.f||vx>770.f||vy<-270.f||vy>-137.f||vz<514.f||vz>550.f)) {
            me().health=me().maxHealth;enterEvadeModeOf(me());return;
        }
        for(auto& [id,v]:permafrost)v.second=v.second>diff?v.second-diff:0;
        if(permafrostMs<=diff) {
            permafrostMs=2000;
            for(auto* p:osony::instancePlayers(*this))
                if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=2500.f&&!sheltered(*p)) {
                    auto& st=permafrost[p->guid];
                    if(st.second&&st.first>=10&&isHeroic())setInstanceCriteria(12993,0,false); // SetData(1, stacks): DATA_ACHIEV_ELEVEN
                    st.first=uint8_t(st.second?std::min<int>(st.first+1,255):1);st.second=3000;
                    osony::carriedDamage(*this,*p,kPermafrostCarried,16,200,200);
                }
        } else permafrostMs-=diff;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evThrowSaronite:
                    canSayBoulderHit=true;
                    if(auto* p=playerUnit(selectTarget(Select::Random,0,140.f,true))) {
                        talk(kWhisperBoulder,p->guid);
                        const float x=p->x,y=p->y,z=p->z;
                        if(osony::carriedDamageAround(*this,x,y,z,5.f,kSaroniteCarried,1,3500,3500)&&canSayBoulderHit){canSayBoulderHit=false;talk(kSayBoulderHit);}
                        summonGameObject(kSaroniteRock,x,y,z,0.f,0);boulders.push_back({x,y,z});
                    }
                    events.repeat(urand(12500,20000));
                    break;
                case evJump:
                    if(phase==1) {
                        nearTeleportTo(722.5643f,-234.1615f,527.182f,2.16421f);
                        events.reschedule(evChillingWave,10000);talk(kSayHp66);
                    } else {
                        nearTeleportTo(639.257f,-210.1198f,529.015f,0.523599f);
                        events.reschedule(evDeepFreeze,10000);talk(kSayHp33);
                    }
                    setReactState(2);
                    break;
                case evChillingWave:doCastVictim(kChillingWave);events.repeat(40000);break;
                case evDeepFreeze:
                    if(auto* p=playerUnit(selectTarget(Select::Random,0,0.f,true))){talk(kEmoteDeepFreeze,p->guid);osony::carriedDamage(*this,*p,kDeepFreezeCarried,16,4000,4000);}
                    events.repeat(35000);
                    break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 36476 boss_ick Northrend/FrozenHalls/PitOfSaron/boss_krickandick.cpp
// Ick, carrying Krick (36477, his vehicle accessory). Deviation: Krick is not set down beside him at Ick's death
// (_ExitVehicle); he stays where the accessory is.
// Krick is listed as Ick's summon in creature_ports.json because vehicle_template_accessory installs him on Ick. JustEngagedWith: Krick's aggro line, zone combat; Krick's Toxic
// Waste at 3-5 s (7-10 s, 2.5 s while Krick is busy) and Shadow Bolt at 10 s (14 s), Ick's Mighty Kick at 10-20 s (20-25 s),
// a special at 25 s (25-30 s): Pursuit (Krick's line, Ick chasing a random character within 70 yd, passive, for 12 s),
// Poison Nova (Krick's line, Ick's emote) or Explosive Barrage (Krick's lines, 20 s). A lethal hit puts Krick down beside
// him and starts Krick's outro (action 1). His victim more than 80 yd from the centre heals him to full and evades him.
// Krick says the slay line.
// Deviations:
//  * Pursuit 68987 (refused) is carried as the chase itself (his emote whispered to the target, his victim forced for 12 s).
//  * Explosive Barrage 69012 / 69263 (refused) is carried: for 18 s, every second, an orb at a random character's feet
//    that 5 s later deals Explosive Barrage 69019 (3000 arcane) within 5 yd.
//  * The fight is not gated on the instance's intro progress (the Jaina / Sylvanas intro is not ported).
struct PortIck : LocalBossAI {
    enum : uint32_t { kToxicWaste=69024,kMightyKick=69021,kShadowBolt=69028,kPoisonNova=68989,kBarrageCarried=69019,kKrick=36477 };
    enum : uint8_t { kEmotePoisonNova=0,kEmoteChase=1,kKrickAggro=0,kKrickSlay=1,kKrickBarrage1=2,kKrickBarrage2=3,kKrickPoisonNova=4,kKrickChase=5 };
    enum : uint32_t { evToxicWaste=1,evMightyKick,evShadowBolt,evSpecial,evSetAggressive };
    uint64_t pursued=0;
    using LocalBossAI::LocalBossAI;
    LocalRealmNpc* krick(){return findNearestCreature(kKrick,30.f,true);}
    void reset() override {pursued=0;setReactState(2);LocalBossAI::reset();}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        if(auto* k=krick())talkBy(*k,kKrickAggro);
        doZoneInCombat();
        events.reschedule(evToxicWaste,urand(3000,5000));events.reschedule(evMightyKick,urand(10000,20000));
        events.reschedule(evShadowBolt,10000);events.reschedule(evSpecial,25000);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(damage>=me().health)if(auto* k=krick()) {
            doActionOf(*k,1);
        }
    }
    void killedUnit(uint64_t v) override {
        if(v==victim()&&me().npcReactState==0)setReactState(2);
        if(playerUnit(v))if(auto* k=krick())talkBy(*k,kKrickSlay);
    }
    bool krickBusy(){auto* k=krick();return !k||k->npcCastingSpellId;}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        float vx,vy,vz;
        if(unitPosition(victim(),vx,vy,vz)&&distance2(vx,vy,vz,me().homeX,me().homeY,me().homeZ)>80.f*80.f) {
            me().health=me().maxHealth;enterEvadeModeOf(me());return;
        }
        if(pursued)if(auto* p=playerUnit(pursued);p&&!p->dead){resetAllThreat();addThreat(pursued,100000);me().targetGuid=pursued;}
        scheduler.update(diff);
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evToxicWaste:
                    if(!krickBusy())if(const uint64_t t=selectTarget(Select::Random,0,40.f,true)){castSpellBy(*krick(),t,kToxicWaste);events.repeat(urand(7000,10000));break;}
                    events.repeat(2500);
                    break;
                case evMightyKick:doCastVictim(kMightyKick);events.repeat(urand(20000,25000));break;
                case evShadowBolt:
                    if(!krickBusy())if(const uint64_t t=selectTarget(Select::Random,0,35.f,true)){castSpellBy(*krick(),t,kShadowBolt);events.repeat(14000);break;}
                    events.repeat(2500);
                    break;
                case evSetAggressive:pursued=0;setReactState(2);break;
                case evSpecial:
                    switch(urand(0,2)) {
                        case 0:
                            if(auto* k=krick())talkBy(*k,kKrickChase);
                            if(const uint64_t t=selectTarget(Select::Random,0,70.f,true)){talk(kEmoteChase,t);pursued=t;setReactState(0);events.reschedule(evSetAggressive,12000);}
                            break;
                        case 1:
                            if(auto* k=krick()){talkBy(*k,kKrickPoisonNova);talk(kEmotePoisonNova);}
                            doCastSelf(kPoisonNova);
                            break;
                        default:
                            if(auto* k=krick()){talkBy(*k,kKrickBarrage1);talkBy(*k,kKrickBarrage2);}
                            for(uint32_t i=0;i<18;++i)scheduler.schedule(1000*i,[this](LocalTaskContext&){
                                if(auto* p=naxx2::randomPlayer(*this,me().x,me().y,me().z,100.f)) {
                                    const float x=p->x,y=p->y,z=p->z;
                                    scheduler.schedule(5000,[this,x,y,z](LocalTaskContext&){osony::carriedDamageAround(*this,x,y,z,5.f,kBarrageCarried,64,3000,3000);});
                                }
                            });
                            events.delayEvents(20000);
                            break;
                    }
                    events.repeat(urand(25000,30000));
                    break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 36794 npc_pos_tyrannus_events Northrend/FrozenHalls/PitOfSaron/pit_of_saron.cpp
// the Tyrannus event speaker (NullCreatureAI). Krick's outro (DoAction 1 from Krick's port, the boss_krick events 2 /
// 6 / 10 / 11 it runs on this creature): placed at SBSTyrannusStartPos at 10 s, SAY_TYRANNUS_KRICK_1 at 46.5 s and _2 at 59 s,
// MovePoint 1 to (809.4, 74.7, 541.5) at 68 s; arriving it moves to PTSTyrannusWaitPos1 (point 2) and faces it. SetData
// (the area triggers' SmartAI 5578 / 5579 / 5580; only with Garfrost and Ick DONE): 2 / 1 counts a kill down; 1 / 1 at
// FINISHED_KRICK_SCENE within 3 yd of the first wait point - AFTER_WARN_1, SAY_TYRANNUS_AMBUSH_1, ten kills to go, the
// first ambush (event 30) and the move to the second wait point 25 s later; 1 / 2 at AFTER_WARN_1 with no kill left -
// AFTER_WARN_2, SAY_TYRANNUS_AMBUSH_2, (heroic ? 12 : 6) kills, the second wave (event 60) and the take-off 20 s later
// (event 5, then the third wait point); 1 / 3 at AFTER_WARN_2 with no kill left - AFTER_TUNNEL_WARN and the Tyrannus voice's
// SAY_TYRANNUS_TRAP_TUNNEL (said here). The first ambush: two Ymirjar Deathbringers 36892 (passive, not attackable) run to
// their places; arrived, each casts 69516 and 3 s later four Ymirjar (two Wrathbringers 36840, two Flamebearers 36893) come at
// its side, the Deathbringer aggressive 3.5 s after. The second wave: four Fallen Warriors 36841 and two Wrathbone
// Coldwraiths 36842 run up the tunnel to their places, and in heroic six more to the far end (DUNGEON_DIFFICULTY_HEROIC).
// Deviations: the spline paths are straight runs to their last point (the deathbringers count as arrived within 2 yd); no
// AzerothCore script counts the kills (nothing calls SetData(2, 1) at the pin), so the second wave and the tunnel warning wait
// for that count as there; the voice creature 36795 is not summoned (its line is this speaker's own text group 1 of
// 36795, not installed - the warning is the progress alone); the take-off is a point move 30 yd up.
struct PortTyrannusEvents : LocalCreatureAI {
    static constexpr float kStart[4]={781.127f,265.825f,552.31f,0.f},kWait1[4]={923.45f,82.65f,582.44f,3.59f},
                           kWait2[4]={907.27f,-53.86f,617.31f,1.69f},kWait3[4]={1117.93f,-125.16f,760.34f,0.10f};
    enum : uint8_t { kSayKrick1=0,kSayKrick2=1,kSayAmbush1=2,kSayAmbush2=3 };
    enum : uint32_t { kDeathbringer=36892,kWrathbringer=36840,kFlamebearer=36893,kFallenWarrior=36841,kColdwraith=36842 };
    uint32_t killsLeft=0;
    uint64_t deathbringer[2]={0,0};
    float dbEnd[2][3]={{915.10f,75.31f,553.81f},{883.15f,54.6254f,528.5f}};
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);sightAggro=false;}
    uint32_t progress(){return me().instanceId?g.pitOfSaronProgress(me().instanceId):0;}
    void setProgress(uint32_t v){if(me().instanceId)g.pitOfSaronSetData(me().instanceId,PitOfSaronInstance::kDataProgress,v);}
    void doAction(int32_t a) override {
        if(a!=1)return; // Krick's outro
        scheduler.schedule(10000,[this](LocalTaskContext&){nearTeleportTo(kStart[0],kStart[1],kStart[2],kStart[3]);me().homeX=kStart[0];me().homeY=kStart[1];me().homeZ=kStart[2];});
        scheduler.schedule(46500,[this](LocalTaskContext&){talk(kSayKrick1);});
        scheduler.schedule(59000,[this](LocalTaskContext&){talk(kSayKrick2);});
        scheduler.schedule(68000,[this](LocalTaskContext&){movePoint(1,809.39f,74.69f,541.54f);});
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        switch(id) {
            case 1:events.schedule(1,0);break;
            case 2:events.schedule(2,0);break;
            case 3:events.schedule(4,0);break;
            case 10:events.schedule(6,0);break; // the take-off's end
            default:break;
        }
    }
    void setData(uint32_t type,uint32_t id) override {
        if(me().dead||bossState(PitOfSaronInstance::kDataGarfrost)!=kLocalBossDone||bossState(PitOfSaronInstance::kDataIck)!=kLocalBossDone)return;
        if(type==2){if(id==1&&killsLeft)--killsLeft;return;}
        if(type!=1)return;
        switch(id) {
            case 1:
                if(progress()!=2||distance2(me().x,me().y,me().z,kWait1[0],kWait1[1],kWait1[2])>9.f)return;
                setProgress(3);talk(kSayAmbush1);killsLeft=10;
                events.schedule(30,0);events.schedule(3,25000);
                break;
            case 2:
                if(progress()!=3||killsLeft)return;
                setProgress(4);talk(kSayAmbush2);killsLeft=isHeroic()?12:6;
                events.schedule(60,0);events.schedule(5,20000);
                break;
            case 3:
                if(progress()!=4||killsLeft)return;
                setProgress(5); // AFTER_TUNNEL_WARN (the voice's SAY_TYRANNUS_TRAP_TUNNEL: see the deviations)
                break;
            default:break;
        }
    }
    LocalRealmNpc* add(uint32_t entry,float x,float y,float z,float o){return summon(entry,x,y,z,o,kLocalSummonCorpseTimed,300000);}
    void run(LocalRealmNpc& c,float x,float y,float z){c.npcWalking=false;c.homeX=x;c.homeY=y;c.homeZ=z;g.npcMovePoint(c,0,x,y,z);}
    bool arrived(int i) {
        auto* c=g.npc(deathbringer[i]);
        return c&&!c->dead&&distance2(c->x,c->y,c->z,dbEnd[i][0],dbEnd[i][1],dbEnd[i][2])<=4.f;
    }
    void wave(const float (*start)[4],int n,float ex,float ey,float ez,float facing) {
        for(int i=0;i<n;++i)if(auto* s=add(i<4?kFallenWarrior:kColdwraith,start[i][0],start[i][1],start[i][2],start[i][3])) {
            // MovePosition(endPos, the distance from the first start, the angle from it + facing)
            const float d=std::sqrt(distance2(start[i][0],start[i][1],0.f,start[0][0],start[0][1],0.f));
            const float a=std::atan2(start[0][1]-start[i][1],start[0][0]-start[i][0])+facing;
            run(*s,ex+d*std::cos(a),ey+d*std::sin(a),ez);
        }
    }
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        events.update(diff);
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case 1:movePoint(2,kWait1[0],kWait1[1],kWait1[2]);break;
                case 2:setFacing(kWait1[3]);break;
                case 3:movePoint(3,kWait2[0],kWait2[1],kWait2[2]);break;
                case 4:setFacing(kWait2[3]);break;
                case 5:movePoint(10,me().x+2.f*std::cos(me().orientation),me().y+2.f*std::sin(me().orientation),me().z+30.f);break; // MoveTakeoff
                case 6:movePoint(4,kWait3[0],kWait3[1],kWait3[2]);break;
                case 30:
                    for(int i=0;i<2;++i)if(auto* c=add(kDeathbringer,i?949.05f:950.61f,i?61.18f:50.91f,i?566.60f:567.85f,i?1.73f:1.82f)) {
                        deathbringer[i]=c->guid;c->npcReactState=0;g.npcSetUnitFlags(*c,kLocalUnitFlagNonAttackable,true);
                        run(*c,dbEnd[i][0],dbEnd[i][1],dbEnd[i][2]);
                    }
                    events.schedule(31,500);events.schedule(32,500);
                    break;
                case 31:case 32: {
                    const int i=id==31?0:1;
                    if(arrived(i)){if(auto* c=g.npc(deathbringer[i]))castSpellBy(*c,0,69516,false);events.schedule(i?34:33,3000);}
                    else if(auto* c=g.npc(deathbringer[i]);c&&!c->dead)events.schedule(id,500);
                    break;
                }
                case 33:
                    add(kWrathbringer,919.733f,89.0972f,558.959f,3.85718f);add(kWrathbringer,911.936f,63.3542f,547.698f,3.735f);
                    add(kFlamebearer,909.356f,83.1684f,551.717f,3.57792f);add(kFlamebearer,920.946f,69.1667f,557.594f,3.1765f);
                    events.schedule(35,3500);
                    break;
                case 34:
                    add(kWrathbringer,879.464f,41.1997f,521.394f,3.735f);add(kWrathbringer,885.715f,65.5156f,533.631f,3.85718f);
                    add(kFlamebearer,876.884f,61.0139f,527.715f,3.57792f);add(kFlamebearer,889.49f,45.2865f,527.233f,3.97935f);
                    events.schedule(36,3500);
                    break;
                case 35:case 36:
                    if(auto* c=g.npc(deathbringer[id==35?0:1]);c&&!c->dead){c->npcReactState=2;g.npcSetUnitFlags(*c,kLocalUnitFlagNonAttackable,false);}
                    break;
                case 60: {
                    static constexpr float s1[6][4]={{927.11f,-72.60f,592.2f,1.52f},{922.92f,-72.64f,592.3f,1.52f},{930.46f,-72.57f,592.1f,1.52f},
                                                     {934.52f,-72.52f,592.1f,1.52f},{934.57f,-77.66f,592.20f,1.52f},{927.15f,-77.07f,592.20f,1.52f}};
                    wave(s1,6,926.10f,-46.63f,591.2f,1.52f);
                    if(isHeroic()) { // DUNGEON_DIFFICULTY_HEROIC: six more to the far end (through 928.4, -29.3, 589)
                        static constexpr float s2[6][4]={{925.485f,-65.67f,592.5f,1.4f},{921.77f,-65.10f,592.5f,1.4f},{929.19f,-66.24f,592.5f,1.4f},
                                                         {932.46f,-66.74f,592.5f,1.4f},{924.66f,-71.03f,592.5f,1.4f},{928.81f,-71.66f,592.5f,1.4f}};
                        wave(s2,6,937.8f,21.20f,574.6f,1.4f);
                    }
                    break;
                }
                default:break;
            }
        }
    }
};

// port 37581 npc_pos_martin_or_gorkun_second Northrend/FrozenHalls/PitOfSaron/pit_of_saron.cpp
// port 37580 npc_pos_martin_or_gorkun_second Northrend/FrozenHalls/PitOfSaron/pit_of_saron.cpp
// Gorkun Ironskull / Martin Victus at the tunnel's end (summoned by at_tyrannus_event_starter). At its creation: Tyrannus'
// SAY_BOSS_TYRANNUS_INTRO_1 (the speaker 36794's group 0 is the boss's own text group 0: said by Tyrannus 36658), Tyrannus
// in combat with the zone at the nearest character within 100 yd; then the sixteen freed slaves (TSData; an Alliance
// instance's Alliance slaves) come from TSSpawnPos one each 150 ms to their places; its line at 15 s (Gorkun 51 / Martin 69),
// 8 s later Tyrannus' SAY_BOSS_TYRANNUS_INTRO_2, all facing 5.26, Fallen Warriors 36841 (at most three) every 3 s from 15 s
// later, and Tyrannus' DoAction(1) 15 s later. DoAction 1: its summons go; DoAction 2 (Tyrannus dead): the warriors go, it
// walks to TSCenterPos and the slaves cheer and walk off; arrived, 1 s later its outro line (61 / 68). Deviations: the
// second leader's DoAction(1) and Sindragosa's kill (DoAction 3) are not run (neither is ported); the slaves and warriors
// are not set in combat with each other.
struct PortPosGeneralSecond : LocalCreatureAI {
    static constexpr float kSpawn[4]={1069.49f,88.99f,631.5f,2.0f},kCenter[4]={990.48f,165.37f,628.157f,5.7f},kHeight=628.157f;
    struct Slave { uint8_t kind; float x,y; };
    static constexpr Slave kSlaves[16]={{3,1047.8f,126.01f},{3,1049.21f,127.10f},{3,1051.68f,129.02f},{3,1053.24f,130.23f},
        {1,1044.82f,121.30f},{1,1049.33f,124.01f},{1,1056.79f,130.86f},{2,1045.56f,118.46f},{2,1047.75f,120.85f},{2,1052.93f,124.156f},
        {2,1057.35f,127.95f},{2,1059.18f,129.86f},{2,1049.865f,118.735f},{2,1052.32f,121.827f},{2,1055.38f,123.99f},{2,1058.723f,125.98f}};
    std::vector<uint64_t> summons; uint8_t i=0; bool started=false;
    using LocalCreatureAI::LocalCreatureAI;
    bool martin() const {return entry==37580;}
    LocalRealmNpc* tyrannusBoss(){return me().instanceId?g.instanceCreature(PitOfSaronInstance::kMap,me().instanceId,PitOfSaronInstance::kTyrannus):nullptr;}
    uint32_t slaveEntry(uint8_t kind) const {
        if(martin())return kind==1?37576u:kind==2?37575u:37572u; // NPC_FREED_SLAVE_*_ALLIANCE
        return kind==1?37579u:kind==2?37578u:37577u;
    }
    void reset() override {
        setReactState(0);sightAggro=false;
        if(started)return;
        started=true;i=0;events.reset();events.schedule(1,500);events.schedule(2,15000);
        if(auto* t=tyrannusBoss())if(auto* ai=g.ensureCreatureAI(*t,players())) {
            talkOf(*t,0); // SAY_BOSS_TYRANNUS_INTRO_1
            if(const uint64_t p=selectNearbyPlayer(100.f)){attackStart(*t,p);doZoneInCombat(t);}
        }
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(summons,s.guid);}
    void despawnEntry(uint32_t e){for(const auto id:std::vector<uint64_t>(summons))if(auto* c=g.npc(id);c&&(!e||c->entry==e))despawnOrUnsummon(*c);}
    void movementInform(uint32_t type,uint32_t id) override {if(type==kLocalMotionPoint&&id==2)events.schedule(5,1000);}
    void doAction(int32_t a) override {
        if(a==1)despawnEntry(0);
        else if(a==2) {
            events.reset();despawnEntry(36841);
            movePoint(2,kCenter[0],kCenter[1],kCenter[2]);
            for(const auto id:summons)if(auto* c=g.npc(id);c&&!c->dead) {
                const float ang=1.92f+float(urand(0,44))/100.f,dist=float(urand(50,85));
                g.npcMovePoint(*c,0,kSpawn[0]+std::cos(ang)*dist,kSpawn[1]+std::sin(ang)*dist,628.2f);
            }
        }
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        switch(events.execute()) {
            case 1:
                if(i<16) {
                    if(auto* c=summon(slaveEntry(kSlaves[i].kind),kSpawn[0],kSpawn[1],kSpawn[2],kSpawn[3],kLocalSummonManual,0))
                        g.npcMovePoint(*c,0,kSlaves[i].x,kSlaves[i].y,kHeight);
                    ++i;events.schedule(1,150);
                }
                break;
            case 2:talk(martin()?69:51);events.schedule(3,8000);break; // SAY_GENERAL_*_TRASH
            case 3:
                if(auto* t=tyrannusBoss())talkOf(*t,1); // SAY_BOSS_TYRANNUS_INTRO_2
                setFacing(5.26f);setHomeHere();
                for(const auto id:summons)if(auto* c=g.npc(id)){c->orientation=5.26f;c->homeX=c->x;c->homeY=c->y;c->homeZ=c->z;}
                events.schedule(10,15000);events.schedule(4,15000);
                break;
            case 4:if(auto* t=tyrannusBoss())doActionOf(*t,1);break;
            case 5:setFacing(kCenter[3]);talk(martin()?68:61);break; // SAY_GENERAL_*_OUTRO_1
            case 10: {
                uint32_t n=0;for(const auto id:summons)if(auto* c=g.npc(id);c&&!c->dead&&c->entry==36841)++n;
                if(n<3)if(auto* c=summon(36841,1060.95f,102.79f,630.2f,2.01f,kLocalSummonCorpseTimed,5000)) {
                    const float o=float(urand(0,1000))/100.f;
                    g.npcMovePoint(*c,0,1047.f+o,118.f+o,628.2f);c->homeX=me().x;c->homeY=me().y;c->homeZ=me().z;
                }
                events.schedule(10,3000);
                break;
            }
            default:break;
        }
    }
};

// port 36477 boss_krick Northrend/FrozenHalls/PitOfSaron/boss_krickandick.cpp
// Krick: NullCreatureAI riding Ick; Ick's port speaks and casts through him. Action 1 (Ick's death) starts his outro.
// the outro sets DATA_INSTANCE_PROGRESS to INSTANCE_PROGRESS_FINISHED_KRICK_SCENE at once and hands the Tyrannus event
// speaker its part (PortTyrannusEvents: its place at 10 s, its two lines at 46.5 s and 59 s, its move at 68 s).
// The first leader's part (Jaina / Sylvanas, PortPosLeader DoAction 2): its walk and lines. His three outro lines are said
// (3 s, 16.5 s and 40 s after), then he dies (44 s).
struct PortKrick : LocalCreatureAI {
    enum : uint8_t { kSayOutro1=6,kSayOutro2=7,kSayOutro3=8 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);setCombatMovement(false);}
    void doAction(int32_t a) override {
        if(a!=1)return;
        if(me().instanceId)g.pitOfSaronSetData(me().instanceId,PitOfSaronInstance::kDataProgress,2); // 4.1899 FINISHED_KRICK_SCENE
        if(auto* t=g.instanceCreature(PitOfSaronInstance::kMap,me().instanceId,PitOfSaronInstance::kTyrannusEvent))
            if(auto* ai=g.ensureCreatureAI(*t,players()))ai->doAction(1);
        if(me().instanceId)if(auto* l=g.pitOfSaronLeader(me().instanceId))if(auto* ai=g.ensureCreatureAI(*l,players()))ai->doAction(2); // 4.1899
        scheduler.schedule(3000,[this](LocalTaskContext&){talk(kSayOutro1);});
        scheduler.schedule(16500,[this](LocalTaskContext&){talk(kSayOutro2);});
        scheduler.schedule(40000,[this](LocalTaskContext&){talk(kSayOutro3);});
        scheduler.schedule(44000,[this](LocalTaskContext&){me().health=1;g.npcKillSelf(me(),players());});
    }
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
};

// the Pit of Saron slaves (quests 24498 / 24507 The Path to the Citadel). The Ball and chain goobers 201969 / 202168
// carry spell 71291 (FORCE_CAST): the user casts Slave Trigger (Closest) 71281 (spell_pos_slave_trigger_closest), whose dummy
// hits the nearest living slave (conditions: 36764-36767 Alliance, 36770-36773 Horde) within its 5 yd range. A slave still in
// its shackled emote gives RewardPlayerAndGroupAtEvent(36764) and (36770) (the quest's own entry counts), drops the emote,
// says its line and despawns 7 s later. Deviations: the SlaveRunEvent (the freed slave running off 3 s later) is not carried -
// it stands until the despawn; the dummy's target is the nearest slave to the user, as the closest-target condition picks it.
void pitOfSaronBallAndChainUsed(LocalRealmPlayer& p,const LocalGameObject& ball,const std::vector<LocalRealmPlayer*>& players) {
    if(p.mapId!=658u||!p.instanceId||(ball.entry!=201969u&&ball.entry!=202168u))return;
    static constexpr uint32_t kSlaves[]={36764u,36765u,36766u,36767u,36770u,36771u,36772u,36773u};
    LocalRealmNpc* slave=nullptr;float best=5.f*5.f;
    for(auto& m:npcs) {
        if(m.dead||m.npcDespawned||m.npcUnsummoned||m.npcDespawnPending||m.instanceId!=p.instanceId||m.mapId!=p.mapId)continue;
        if(std::find(std::begin(kSlaves),std::end(kSlaves),m.entry)==std::end(kSlaves))continue;
        if(m.npcEmoteStateSet&&!m.npcEmoteState)continue; // prevent using multiple times (UNIT_NPC_EMOTESTATE already cleared)
        const float d=distance2(m.x,m.y,m.z,p.x,p.y,p.z);
        if(d<=best){best=d;slave=&m;}
    }
    if(!slave)return;
    // Player::RewardPlayerAndGroupAtEvent: the living party members within 74 yd too.
    const auto group=partyOf(p.guid);
    for(auto* m:players)if(m&&(m==&p||(group&&partyOf(m->guid)==group&&!m->dead&&m->mapId==p.mapId&&m->instanceId==p.instanceId&&
        distance2(m->x,m->y,m->z,p.x,p.y,p.z)<=74.f*74.f))){npcKillCredit(*m,36764u);npcKillCredit(*m,36770u);}
    slave->npcEmoteState=0;slave->npcEmoteStateSet=true;
    slave->npcDespawnPending=true;slave->npcDespawnDelayMs=7000;slave->npcDespawnRespawnSeconds=0;
    if(content->creatureText(slave->entry,0))smartSpeak(slave->guid,0,p.guid,players);
    LOG_INFO("[LOCAL_INSTANCE_PORT] pit of saron slave freed instance=",p.instanceId," player=",p.guid," slave=",slave->entry);
}
