// boss ports: Onyxia's Lair (map 249: boss_onyxia, npc_onyxian_lair_guard), the Vault of Archavon's Archavon
// (map 624: boss_archavon) and the Obsidian Sanctum (map 615: boss_sartharion, boss_sartharion_tenebron / _shadron /
// _vesperon, npc_twilight_summon). The encounter states and the stored creatures are the generated instance tables
// (instance_onyxias_lair's and instance_obsidian_sanctum's ObjectData and SetBossNumber); what those instance scripts add
// beyond them is achievement bookkeeping and the shared twilight portal. 4.1871: She Deep Breaths More, Less Is More and the
// Twilight achievements are kept (setInstanceCriteria / the player count); Many Whelps (4.1899 the egg traps, see PortOnyxia), Volcano
// Blows (a per-character flag) and the portal are not (see the Sartharion deviations).
//
// Spells the generator refuses are carried by the ports, each named where it is: the damage of a refused spell is dealt
// as that spell's damage (Impl::npcAuraDamage, the spell's school and its Spell.dbc base points and die sides), at the
// targets its implicit targets would pick, with no aura, knockback or visual of its own.

struct osony { // a struct: these helpers are members of LocalGameplay::Impl
/// Every living character in the creature's instance.
static std::vector<LocalRealmPlayer*> instancePlayers(LocalCreatureAI& ai) {
    std::vector<LocalRealmPlayer*> out;
    const auto& m=ai.me();
    for(auto* p:ai.players())if(p&&!p->dead&&p->health&&!p->ghost&&p->mapId==m.mapId&&p->instanceId==m.instanceId)out.push_back(p);
    return out;
}
/// A refused spell's damage, shown as that spell: base points + 1 .. base points + die sides.
static void carriedDamage(LocalCreatureAI& ai,LocalRealmPlayer& p,uint32_t spell,uint32_t school,uint32_t lo,uint32_t hi) {
    ai.g.npcAuraDamage(ai.me(),p,spell,school,ai.urand(lo,hi),ai.players(),false);
}
/// The carried damage at every character within `radius` of a point (TARGET_UNIT_DEST_AREA_ENEMY / SRC_AREA_ENEMY).
static uint32_t carriedDamageAround(LocalCreatureAI& ai,float x,float y,float z,float radius,uint32_t spell,uint32_t school,uint32_t lo,uint32_t hi) {
    uint32_t hit=0;
    for(auto* p:instancePlayers(ai))if(distance2(p->x,p->y,p->z,x,y,z)<=radius*radius){carriedDamage(ai,*p,spell,school,lo,hi);++hit;}
    return hit;
}
/// Distance in the plane from a point to the segment a-b.
static float segmentDistance2d(float px,float py,float ax,float ay,float bx,float by) {
    const float dx=bx-ax,dy=by-ay,len=dx*dx+dy*dy;
    float t=len>0.f?((px-ax)*dx+(py-ay)*dy)/len:0.f;
    t=std::clamp(t,0.f,1.f);
    const float cx=ax+t*dx-px,cy=ay+t*dy-py;
    return std::sqrt(cx*cx+cy*cy);
}
/// The point lies within `arc` radians around the creature's facing (WorldObject::HasInArc).
static bool inFront(const LocalRealmNpc& m,float x,float y,float arc) {
    float a=std::atan2(y-m.y,x-m.x)-m.orientation;
    while(a>float(M_PI))a-=float(2*M_PI);
    while(a<-float(M_PI))a+=float(2*M_PI);
    return std::fabs(a)<=arc/2.f;
}
static bool alive(const LocalRealmNpc* m){return m&&!m->dead&&!m->npcUnsummoned&&!m->npcDespawned;}
};

// ================================================================ Onyxia's Lair

// port 10184 boss_onyxia Kalimdor/OnyxiasLair/boss_onyxia.cpp
// Onyxia. Her pull line, the Onyxian Lair Guard summoned at the pull (TEMPSUMMON_MANUAL_DESPAWN, waiting until the
// air phase). Phase 1 (grounded): Wing Buffet at 10-20 s (15-30 s), Flame Breath at 10-20 s (10-20 s), Tail Sweep at 15-20 s
// (15-20 s), Cleave at 2-5 s (2-5 s). At 65 % the air phase: passive, the threat list reset, she walks to the south spot,
// lifts off with her line, flies to the north spot; at each of the eight spots two Fireballs 4 s apart at random characters,
// then a step clockwise, anticlockwise or a Deep Breath across the room (her breath emote, 8.25 s later the flight to the
// opposite spot); the whelp spam (a whelp from each side cave every 0.6 s, 40 in all) at the lift-off and every 90 s, a Lair
// Guard every 30 s. At 40 % she lands with her line (at the south spot), resets her threat, attacks the top of the list again
// with Bellowing Roar and the phase 1 events, Bellowing Roar every 22 s, two whelps every 30 s. Farther than 95 yd from her
// home she evades with her evade line (CheckInRoom). A slay line on characters.
// Deviations:
//  * Wing Buffet 18500 (a SPELL_ATTR / custom-attribute special case for the generator) is carried as its damage (21678-24322
//    physical) at the characters within 20 yd in her front cone (TARGET_UNIT_CONE_ENEMY_24); its knockback is not.
//  * Bellowing Roar 18431 (the fear aura) and Eruption 17731 (the Onyxia Trigger's floor eruption) are refused: Bellowing
//    Roar is not cast (no fear), and the trigger's Eruption damage is not dealt (the lair's floor fissures are not placed).
//  * The eight Deep Breath spells (17086 ...: chains of triggered spells, refused) are carried as their damage (6375-8625
//    fire) once at each character within 15 yd of her flight line across the room, 2 s into the breath.
//  * Summon Onyxian Whelp 17646 and Summon Lair Guard 68968 (refused summons) are summoned by the port at the reference's
//    points. Flying is not shown: her air spots carry the height.
//  * 4.1899 the Onyxia Eggs (go 176511, GAMEOBJECT_TYPE_TRAP: 10 yd diameter, 3 s start delay, despawned at its cast,
//    respawn 60 s) are kept by her port at their 119 gameobject rows (AzerothCore gameobject guids 150444-150562), not shown:
//    a character within 5 yd of a ready egg spends it - the trap's Create Onyxia Spawner 17647 and the Whelp Spawner's
//    (176510) Summon Onyxian Whelp 17646 (2 s cast) become a whelp summoned there 2 s later; instance_onyxias_lair's
//    OnGameObjectCreate tells her ACTION_WHELP_SUMMONED at once, counted (DATA_WHELP_SUMMONED) while _manyWhelpsAvailable
//    (the 10 s from her lift-off): 50 make Many Whelps! Handle It! (ManyWhelpsCounter, back to 0 at NOT_STARTED).
struct PortOnyxia : LocalBossAI {
    enum : uint32_t { kWingBuffetCarried=18500, kFlameBreath=18435, kCleave=68868, kTailSweep=68867, kFireball=18392,
                      kDeepBreathCarried=17086, kWhelp=11262, kLairGuard=36561 };
    enum : uint8_t { kSayAggro=0, kSayKill=1, kSayPhase2=2, kSayPhase3=3, kEmoteBreath=4, kSayEvade=5 };
    enum : uint8_t { kPhaseNone=0, kPhaseGrounded=1, kPhaseAir=2, kPhaseLanded=3 };
    enum : uint32_t { evWingBuffet=1, evFlameBreath=2, evTailSweep=3, evCleave=4, evStartPhase2=5, evFireball1=6, evFireball2=7,
                      evStepCw=8, evStepAcw=9, evStepAcross=10, evBreath=11, evStartPhase3=12, evPhase3Attack=13, evRoar=14,
                      evWhelpSpam=15, evLairGuard=16, evSummonWhelp=17, evLiftoff=31, evFlyStoN=32, evLand=33 };
    enum : uint32_t { kPointGroundSouth=10, kPointTakeoff=11, kPointPreLand=12, kPointLand=13 };
    struct Move { uint8_t dest; bool breath; float x,y,z,o; };
    static constexpr Move kMove[9]={
        {0,false,-64.496f,-214.906f,-84.4f,0.f},              // south ground
        {5,true,-64.496f,-214.906f,-60.f,0.f},                // south (S_TO_N)
        {6,true,-59.809f,-190.758f,-60.f,7.f*float(M_PI)/4.f}, // south-west
        {7,true,-29.450f,-180.600f,-60.f,float(M_PI)+float(M_PI)/2.f}, // west
        {8,true,6.895f,-180.246f,-60.f,float(M_PI)+float(M_PI)/4.f},   // north-west
        {1,true,22.876f,-217.152f,-60.f,float(M_PI)},          // north
        {2,true,10.2191f,-247.912f,-60.f,3.f*float(M_PI)/4.f}, // north-east
        {3,true,-31.496f,-250.123f,-60.f,float(M_PI)/2.f},     // east
        {4,true,-63.5156f,-240.096f,-60.f,float(M_PI)/4.f}};   // south-east
    uint8_t phase=kPhaseNone,currentWp=0,whelpCount=0;
    bool whelpSpam=false;
    int32_t whelpSpamTimer=0;
    static constexpr float kEggs[119][3]={
        {-113.549f,-198.287f,-92.5772f},{-74.6337f,-262.796f,-94.4129f},{-51.2772f,-165.257f,-93.2615f},{-111.68f,-241.218f,-92.8957f},
        {-49.5906f,-150.509f,-92.4396f},{-109.3f,-192.893f,-93.648f},{-66.8605f,-262.532f,-94.4959f},{-44.6409f,-262.822f,-91.7046f},
        {-86.038f,-247.12f,-93.7162f},{-91.717f,-267.4f,-92.7929f},{-114.866f,-197.405f,-92.714f},{-113.473f,-181.242f,-92.5385f},
        {-103.471f,-199.919f,-93.8398f},{-96.2669f,-191.546f,-93.7112f},{-47.6633f,-165.894f,-91.9484f},{-109.672f,-176.396f,-92.3824f},
        {-104.51f,-218.292f,-95.9924f},{-37.4504f,-159.241f,-91.3623f},{-40.6709f,-271.109f,-91.7795f},{-52.4708f,-263.242f,-93.5507f},
        {-90.6963f,-181.785f,-93.9151f},{-79.7331f,-165.826f,-94.2637f},{-51.989f,-149.852f,-92.4877f},{-63.397f,-270.089f,-93.9065f},
        {-111.575f,-243.442f,-92.8365f},{-29.4053f,-162.407f,-89.9302f},{-87.5961f,-249.819f,-93.9075f},{-98.7962f,-246.976f,-93.9981f},
        {-106.513f,-179.027f,-93.3376f},{-115.037f,-181.69f,-92.3133f},{-45.7833f,-165.022f,-91.9364f},{-95.201f,-182.384f,-93.6637f},
        {-106.301f,-253.522f,-92.4453f},{-111.482f,-182.822f,-92.7533f},{-54.0655f,-265.427f,-93.939f},{-53.8375f,-150.039f,-92.7003f},
        {-37.8847f,-153.093f,-91.4679f},{-113.011f,-239.265f,-92.5883f},{-103.253f,-185.857f,-94.1001f},{-95.5697f,-189.903f,-93.5909f},
        {-70.196f,-171.583f,-94.1259f},{-67.1603f,-160.194f,-93.5402f},{-45.7571f,-151.807f,-92.0807f},{-108.456f,-243.108f,-93.6305f},
        {-112.76f,-232.204f,-92.7439f},{-106.513f,-181.398f,-93.8598f},{-50.1314f,-157.125f,-93.4149f},{-107.777f,-253.579f,-92.3206f},
        {-106.774f,-227.096f,-94.1074f},{-61.4536f,-273.77f,-93.5671f},{-87.3717f,-262.375f,-93.468f},{-71.0221f,-162.055f,-93.7708f},
        {-92.7397f,-173.777f,-93.7896f},{-94.0791f,-166.547f,-93.3145f},{-38.6821f,-274.131f,-91.449f},{-45.5103f,-274.021f,-92.4277f},
        {-112.989f,-208.054f,-93.2037f},{-100.31f,-179.594f,-94.0001f},{-88.0213f,-181.019f,-93.8623f},{-86.2324f,-253.441f,-93.8641f},
        {-90.3045f,-268.137f,-92.6464f},{-99.0315f,-232.903f,-93.8821f},{-104.578f,-211.165f,-96.1757f},{-59.2068f,-166.133f,-94.0845f},
        {-88.6535f,-248.14f,-93.9176f},{-85.7268f,-166.618f,-93.7028f},{-93.1516f,-180.838f,-93.7367f},{-67.8154f,-260.002f,-94.4454f},
        {-35.6781f,-274.806f,-91.542f},{-95.9989f,-256.291f,-92.8816f},{-45.6929f,-276.807f,-92.1201f},{-114.179f,-189.911f,-92.3961f},
        {-110.212f,-220.17f,-94.5324f},{-85.6779f,-161.272f,-92.7821f},{-107.68f,-206.48f,-94.6221f},{-54.8459f,-262.636f,-93.696f},
        {-83.4607f,-171.184f,-94.2168f},{-59.6926f,-155.839f,-93.7256f},{-91.3062f,-179.959f,-93.8679f},{-87.8552f,-269.151f,-92.4986f},
        {-65.2628f,-157.384f,-93.6179f},{-44.8102f,-159.351f,-92.5613f},{-106.704f,-235.043f,-94.3291f},{-110.463f,-210.574f,-95.0231f},
        {-30.9589f,-271.528f,-90.776f},{-99.1198f,-235.404f,-93.9986f},{-111.548f,-199.276f,-92.7356f},{-106.747f,-213.256f,-96.4219f},
        {-107.174f,-221.764f,-95.0417f},{-87.0724f,-164.259f,-93.194f},{-101.612f,-178.335f,-93.7528f},{-99.4653f,-231.539f,-93.7484f},
        {-54.7384f,-158.798f,-94.216f},{-98.9627f,-192.996f,-93.9977f},{-50.4296f,-165.573f,-92.9916f},{-42.0689f,-275.035f,-91.5219f},
        {-47.5397f,-152.736f,-92.5478f},{-29.779f,-158.272f,-90.436f},{-37.4862f,-169.345f,-90.3578f},{-80.2411f,-267.274f,-93.4431f},
        {-44.0785f,-267.144f,-92.2422f},{-50.0996f,-276.138f,-92.8722f},{-86.5817f,-162.188f,-92.9143f},{-74.5684f,-166.841f,-94.4562f},
        {-103.507f,-254.765f,-92.4439f},{-104.113f,-179.037f,-93.7109f},{-111.415f,-246.122f,-92.7656f},{-43.3735f,-165.818f,-91.6861f},
        {-59.5468f,-274.641f,-93.5779f},{-50.3012f,-263.668f,-92.9696f},{-68.2031f,-161.518f,-93.9692f},{-94.0342f,-181.739f,-93.6615f},
        {-111.047f,-201.01f,-92.6798f},{-53.4205f,-157.888f,-94.0279f},{-39.5905f,-153.217f,-91.394f},{-64.9187f,-264.948f,-94.5168f},
        {-35.4725f,-267.161f,-91.1384f},{-98.2849f,-191.193f,-93.9694f},{-103.341f,-249.645f,-93.7727f},
    };
    std::array<uint32_t,119> eggMs{}; // 0 ready, else the respawn (or start delay) left
    std::vector<std::array<float,4>> hatching; // the spawners' 2 s Summon Onyxian Whelp: x, y, z, ms left
    uint32_t manyWhelpsMs=0,manyWhelpsCounter=0;
    void eggTick(uint32_t diff) {
        if(!me().instanceId)return;
        if(manyWhelpsMs)manyWhelpsMs=manyWhelpsMs>diff?manyWhelpsMs-diff:0;
        for(auto& h:hatching)if(h[3]>0.f){h[3]-=float(diff);if(h[3]<=0.f)summon(kWhelp,h[0],h[1],h[2],0.f,kLocalSummonTimedOrCorpse,300000);}
        std::erase_if(hatching,[](const auto& h){return h[3]<=0.f;});
        const auto pl=osony::instancePlayers(*this);
        for(size_t i=0;i<119;++i) {
            if(eggMs[i]){eggMs[i]=eggMs[i]>diff?eggMs[i]-diff:0;continue;}
            const auto& e=kEggs[i];
            for(auto* p:pl) {
                if(distance2(p->x,p->y,p->z,e[0],e[1],e[2])>25.f)continue;
                eggMs[i]=60000+3000; // despawned at the cast; back after 60 s, armed 3 s later
                hatching.push_back({e[0],e[1],e[2],2000.f});
                if(manyWhelpsMs)setInstanceCriteria(12565,12568,++manyWhelpsCounter>=50); // DoAction(ACTION_WHELP_SUMMONED)
                break;
            }
        }
    }
    using LocalBossAI::LocalBossAI;
    void setPhase(uint8_t ph) {
        events.reset();phase=ph;
        if(ph==kPhaseGrounded) {
            events.schedule(evWingBuffet,urand(10000,20000));events.schedule(evFlameBreath,urand(10000,20000));
            events.schedule(evTailSweep,urand(15000,20000));events.schedule(evCleave,urand(2000,5000));
        } else if(ph==kPhaseAir)events.schedule(evStartPhase2,0);
        else if(ph==kPhaseLanded)events.schedule(evStartPhase3,5000);
    }
    void reset() override {
        phase=kPhaseNone;currentWp=0;whelpSpam=false;whelpCount=0;whelpSpamTimer=0;
        manyWhelpsMs=0;manyWhelpsCounter=0;setInstanceCriteria(12565,12568,false); // SetBossState(NOT_STARTED): ManyWhelpsCounter = 0
        events.reset();setReactState(2);
        LocalBossAI::reset();
        setInstanceCriteria(12566,12569,true); // 4.1871 SetBossState(NOT_STARTED): bDeepBreath = true (She Deep Breaths More)
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        setPhase(kPhaseGrounded);
        stopTimedAchievement(6601);startTimedAchievement(6601); // 4.1895 More Dots! timer
        _justEngagedWith();
        summon(kLairGuard,-167.837936f,-200.549332f,-66.343231f,5.598287f,kLocalSummonManual,0);
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSayKill);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(healthBelowPctDamaged(65,damage)&&phase==kPhaseGrounded)setPhase(kPhaseAir);
        else if(healthBelowPctDamaged(40,damage)&&phase==kPhaseAir){interruptNonMeleeSpells();setPhase(kPhaseLanded);}
    }
    /// JustSummoned: the whelps (and the Lair Guards once she is airborne) attack the nearest character within 300 yd.
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        if(s.entry!=kWhelp&&s.entry!=kLairGuard)return;
        if(s.entry==kLairGuard&&phase<kPhaseAir)return;
        LocalRealmPlayer* best=nullptr;float bestD=300.f*300.f;
        for(auto* p:osony::instancePlayers(*this)){const float d=distance2(p->x,p->y,p->z,s.x,s.y,s.z);if(d<=bestD){best=p;bestD=d;}}
        if(best){attackStart(s,best->guid);doZoneInCombat(&s);}
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint&&type!=kLocalMotionEffect)return;
        if(id<9) {
            if(id>0&&phase==kPhaseAir){setFacing(kMove[id].o);currentWp=uint8_t(id);events.schedule(evFireball1,1000);}
            return;
        }
        switch(id) {
            case kPointGroundSouth:setFacing(kMove[0].o);events.schedule(evLiftoff,0);break;
            case kPointTakeoff:setFacing(kMove[1].o);events.schedule(evFlyStoN,0);break;
            case kPointPreLand:setFacing(kMove[1].o);events.schedule(evLand,0);break;
            case kPointLand:events.schedule(evPhase3Attack,0);break;
            default:break;
        }
    }
    /// SummonWhelps: one whelp at each of the two side caves (Summon Onyxian Whelp 17646 is refused: summoned directly).
    void summonWhelps() {
        const float angle=float(urand(0,6283))/1000.f,dist=float(urand(0,4000))/1000.f;
        summon(kWhelp,-33.18f+std::cos(angle)*dist,-258.80f+std::sin(angle)*dist,-89.0f,0.f,kLocalSummonTimedOrCorpse,300000);
        summon(kWhelp,-32.535f+std::cos(angle)*dist,-170.190f+std::sin(angle)*dist,-89.0f,0.f,kLocalSummonTimedOrCorpse,300000);
    }
    void handleWhelpSpam(uint32_t diff) {
        if(!whelpSpam)return;
        if(whelpCount<40) {
            whelpSpamTimer-=int32_t(diff);
            if(whelpSpamTimer<=0){summonWhelps();whelpCount+=2;whelpSpamTimer+=600;}
        } else {whelpSpam=false;whelpCount=0;whelpSpamTimer=0;}
    }
    /// Deep Breath's carried damage: the characters within 15 yd of the flight line from her spot to the opposite one.
    void deepBreath(uint8_t from) {
        const auto& a=kMove[from];const auto& b=kMove[kMove[from].dest];
        for(auto* p:osony::instancePlayers(*this))
            if(osony::segmentDistance2d(p->x,p->y,a.x,a.y,b.x,b.y)<=15.f) {
                osony::carriedDamage(*this,*p,kDeepBreathCarried,4,6375,8625);
                setInstanceCriteria(12566,12569,false); // 4.1871 SpellHitTarget of a Deep Breath spell on a player: DATA_DEEP_BREATH_FAILED
            }
    }
    void wingBuffet() {
        for(auto* p:osony::instancePlayers(*this))
            if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=20.f*20.f&&osony::inFront(me(),p->x,p->y,float(M_PI)/2.f))
                osony::carriedDamage(*this,*p,kWingBuffetCarried,1,21678,24322);
    }
    void updateAI(uint32_t diff) override {
        eggTick(diff);
        if(!updateVictim())return;
        if(distance2(me().x,me().y,0.f,me().homeX,me().homeY,0.f)>95.f*95.f){talk(kSayEvade);enterEvadeModeOf(me());return;}
        events.update(diff);
        handleWhelpSpam(diff);
        if(casting())return;
        switch(events.execute()) {
            case evWingBuffet:wingBuffet();events.repeat(urand(15000,30000));break;
            case evFlameBreath:doCastAOE(kFlameBreath);events.repeat(urand(10000,20000));break;
            case evTailSweep:doCastAOE(kTailSweep);events.repeat(urand(15000,20000));break;
            case evCleave:doCastVictim(kCleave);events.repeat(urand(2000,5000));break;
            case evStartPhase2:
                setReactState(0);stopMoving();resetAllThreat();
                movePoint(kPointGroundSouth,kMove[0].x,kMove[0].y,kMove[0].z);
                break;
            case evLiftoff:
                talk(kSayPhase2);
                manyWhelpsMs=10000; // _manyWhelpsAvailable, EVENT_END_MANY_WHELPS_TIME 10 s later
                movePoint(kPointTakeoff,kMove[1].x+1.f,kMove[1].y,kMove[1].z);
                break;
            case evFlyStoN:
                movePoint(5,kMove[5].x,kMove[5].y,kMove[5].z);
                whelpSpam=true;
                events.schedule(evWhelpSpam,90000);events.schedule(evLairGuard,30000);
                break;
            case evLairGuard:
                summon(kLairGuard,-101.654f,-214.491f,-80.70f,0.f,kLocalSummonManual,0); // Summon Lair Guard 68968 (refused) at its point
                events.repeat(30000);
                break;
            case evWhelpSpam:whelpSpam=true;events.repeat(90000);break;
            case evLand:
                talk(kSayPhase3);
                movePoint(kPointLand,kMove[0].x+1.f,kMove[0].y,kMove[0].z);
                resetAllThreat();
                break;
            case evFireball1:
                if(const uint64_t t=selectTarget(Select::Random,0,200.f,true)){setFacing(angleTo(t));doCast(t,kFireball);}
                events.schedule(evFireball2,4000);
                break;
            case evFireball2: {
                if(const uint64_t t=selectTarget(Select::Random,0,200.f,true)){setFacing(angleTo(t));doCast(t,kFireball);}
                const uint32_t r=urand(0,2);
                events.schedule(r==0?evStepCw:r==1?evStepAcw:evStepAcross,4000);
                break;
            }
            case evStepCw: {uint8_t w=uint8_t(currentWp+1);if(w>8)w=1;movePoint(w,kMove[w].x,kMove[w].y,kMove[w].z);break;}
            case evStepAcw: {uint8_t w=currentWp>1?uint8_t(currentWp-1):uint8_t(8);movePoint(w,kMove[w].x,kMove[w].y,kMove[w].z);break;}
            case evStepAcross: {
                talk(kEmoteBreath);setFacing(kMove[currentWp].o);
                const uint8_t from=currentWp;
                scheduler.schedule(2000,[this,from](LocalTaskContext&){if(phase==kPhaseAir)deepBreath(from);});
                events.schedule(evBreath,8250);
                break;
            }
            case evBreath: {const uint8_t w=kMove[currentWp].dest;movePoint(w,kMove[w].x,kMove[w].y,kMove[w].z);break;}
            case evStartPhase3:movePoint(kPointPreLand,kMove[1].x,kMove[1].y,kMove[1].z);break;
            case evPhase3Attack:
                setReactState(2);
                if(const uint64_t t=selectTarget(Select::MaxThreat,0,0.f,false))attackStart(me(),t);
                // Bellowing Roar 18431 (fear) is refused and not cast; the Onyxia Trigger's Eruption 17731 is refused.
                events.schedule(evWingBuffet,urand(10000,20000));events.schedule(evFlameBreath,urand(10000,20000));
                events.schedule(evTailSweep,urand(15000,20000));events.schedule(evCleave,urand(2000,5000));
                events.schedule(evRoar,15000);events.schedule(evSummonWhelp,10000);
                break;
            case evRoar:events.repeat(22000);break; // Bellowing Roar refused (see above)
            case evSummonWhelp:summonWhelps();events.repeat(30000);break;
            default:break;
        }
        scheduler.update(diff);
        if(phase!=kPhaseAir)doMeleeAttackIfReady();
    }
};

// port 36561 npc_onyxian_lair_guard Kalimdor/OnyxiasLair/boss_onyxia.cpp
// Onyxian Lair Guard: Blast Nova at 15 s (15 s); Ignite Weapon at 10 s (18-21 s, 5 s while disarmed).
// Deviation: Ignite Weapon 68959 (a proc aura) is refused and not cast, so the disarm check has nothing to remove.
struct PortOnyxianLairGuard : LocalCreatureAI {
    enum : uint32_t { kBlastNova=68958 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();}
    void justEngagedWith(uint64_t) override {events.reset();events.schedule(1,15000);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        if(events.execute()==1){doCastAOE(kBlastNova);events.repeat(15000);}
        doMeleeAttackIfReady();
    }
};

// ================================================================ the Vault of Archavon

// port 31125 boss_archavon Northrend/VaultOfArchavon/boss_archavon.cpp
// Archavon the Stone Watcher (a ScriptedAI keeping EVENT_ARCHAVON through SetData: the local encounter state follows
// the generated instance tables): Rock Shards at a random target at 15 s (15 s), Crushing Leap at a random target other than
// the tank at 30 s (30 s), Stomp with its text emote at his victim at 45 s (45 s) and Impale 3 s later, Berserk with its emote
// at 5 min. The generator refuses all but Berserk; the port carries them:
//  * Rock Shards 58678 (a 3 s periodic trigger every 0.1 s of spell_archavon_rock_shards 58941, which casts the two hand
//    visuals and Rock Shards 58695) - thirty hits of 58695's damage (472-529 physical) at the characters within 5 yd of the
//    target, 0.1 s apart; no visuals.
//  * Crushing Leap 58960 (a jump to the target, then the missile 58963) - Archavon is set next to the target and 58963's
//    damage (5000 physical) is dealt within 10 yd of him; its knockback and its forced cast 58965 are not.
//  * Stomp 58663 (the forced Grab 58672 - the victim seated in his vehicle seat and stunned - plus a stun and 3770-4231
//    physical within 60 yd) - the damage alone, at every character within 60 yd; no seat and no stun.
//  * Impale 58666 - its damage (28275-31726 physical) at his victim.
// The Stoned aura of a lost Wintergrasp is not kept (the realm runs no Wintergrasp control of the vault).
struct PortArchavon : LocalBossAI {
    enum : uint32_t { kRockShardsDamage=58695, kCrushingLeapImpact=58963, kStomp=58663, kImpale=58666, kBerserk=47008 };
    enum : uint32_t { evRockShards=1, evCrushingLeap=2, evStomp=3, evImpale=4, evBerserk=5 };
    enum : uint8_t { kEmoteBerserk=0 };
    using LocalBossAI::LocalBossAI;
    /// 4.1871 SetBossState(DONE): instance_vault_of_archavon's death time; Earth, Wind & Fire while Archavon, Emalon and Koralon died
    /// pairwise less than a minute apart.
    void voaCriteria(){recordInstanceDeath();setInstanceCriteria(12018,12019,instanceDeathsWithin({31125,33993,35013},60));}
    // P16 boss_archavon's Reset / JustEngagedWith / JustDied: SetData(EVENT_ARCHAVON, NOT_STARTED / IN_PROGRESS / DONE) - the
    // instance's saved m_auiEncounter its IsEncounterInProgress reads (instanceEncounterInProgress).
    void reset() override {_reset();if(!self->dead&&!engaged())setInstanceData(0,kLocalBossNotStarted);}
    void justDied(uint64_t) override {_justDied();voaCriteria();setInstanceData(0,kLocalBossDone);}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();setInstanceData(0,kLocalBossInProgress);
        events.schedule(evRockShards,15000);events.schedule(evCrushingLeap,30000);
        events.schedule(evStomp,45000);events.schedule(evBerserk,300000);
    }
    void rockShards(uint64_t target) {
        for(uint32_t i=0;i<30;++i)scheduler.schedule(100*i,[this,target](LocalTaskContext&){
            float x,y,z;if(!unitPosition(target,x,y,z))return;
            osony::carriedDamageAround(*this,x,y,z,5.f,kRockShardsDamage,1,472,529);
        });
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evRockShards:
                if(const uint64_t t=selectTarget(Select::Random,0))rockShards(t);
                events.repeat(15000);
                break;
            case evCrushingLeap:
                if(const uint64_t t=selectTarget(Select::Random,0,0.f,false,false)) {
                    float x,y,z;
                    if(unitPosition(t,x,y,z)) {
                        nearTeleportTo(x,y,z,me().orientation);
                        osony::carriedDamageAround(*this,x,y,z,10.f,kCrushingLeapImpact,1,5000,5000);
                    }
                }
                events.repeat(30000);
                break;
            case evStomp:
                // The reference's TextEmote "Archavon the Stone Watcher lunges for <victim>!" is not a creature_text row.
                osony::carriedDamageAround(*this,me().x,me().y,me().z,60.f,kStomp,1,3770,4231);
                events.repeat(45000);
                events.schedule(evImpale,3000);
                break;
            case evImpale:
                if(auto* p=playerUnit(victim()))osony::carriedDamage(*this,*p,kImpale,1,28275,31726);
                break;
            case evBerserk:doCastSelf(kBerserk,true);talk(kEmoteBerserk);break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()){executeEvent(id);if(casting())return;}
        doMeleeAttackIfReady();
    }
};

// ================================================================ the Obsidian Sanctum

// the Obsidian Sanctum's shared names (obsidian_sanctum.h, boss_sartharion.cpp).
struct osdata {
static constexpr uint32_t kSartharion=28860,kTenebron=30452,kShadron=30451,kVesperon=30449,kFireCyclone=30648;
static constexpr uint32_t kDataSartharion=0,kDataTenebron=1,kDataVesperon=2,kDataShadron=3;
static constexpr uint32_t kTwilightEgg=30882,kTwilightWhelp=30890,kDiscipleOfShadron=30688,kDiscipleOfVesperon=30858,
                          kAcolyteOfShadron=31218,kAcolyteOfVesperon=31219,kLavaBlaze=30643,kFlameTsunami=30616,kSafeArea=30494;
static constexpr int32_t kActionSwitchPhase=1,kActionCallDragon=2,kActionDrakeDied=3,kActionStartPatrol=-3;
static constexpr uint32_t kPointLanding=1;
static constexpr float kTenebronEggs[2][6][4]={
    {{3253.09f,657.439f,86.9921f,3.16334f},{3247.76f,662.413f,87.7281f,4.12938f},{3246.01f,656.606f,86.8737f,4.12938f},
     {3246.7f,649.558f,85.8179f,4.12938f},{3238.72f,650.386f,85.9625f,0.897469f},{3257.89f,651.323f,85.9177f,0.897469f}},
    {{3237.24f,524.20f,58.95f,0.0f},{3238.95f,513.96f,58.662f,0.7f},{3245.66f,519.685f,58.78f,0.7f},
     {3254.64f,524.6f,58.811f,1.966f},{3258.9f,534.41f,58.811f,2.08f},{3248.23f,541.93f,58.718f,3.29f}}};
static constexpr float kCyclones[5][4]={{3238.55f,589.14f,57.0f,0.59037f},{3209.70f,475.85f,57.0f,5.86197f},{3282.10f,504.02f,57.0f,5.54346f},
                                        {3209.42f,532.55f,57.0f,3.76777f},{3283.50f,581.75f,57.0f,4.10307f}};
static constexpr float kSafeAreas[2][4]={{3244.14f,512.597f,58.6534f,0.0f},{3242.84f,553.979f,58.8272f,0.0f}};
static constexpr float kPatrol[3][8][3]={ // Vesperon, Tenebron, Shadron
    {{3296.785f,555.0555f,87.29027f},{3266.8242f,575.95245f,89.76242f},{3227.2224f,577.1228f,89.87349f},{3197.2644f,553.5248f,88.651405f},
     {3195.9875f,507.7954f,87.45695f},{3224.5435f,481.11807f,84.70684f},{3265.2356f,481.7216f,83.595764f},{3299.8765f,506.4301f,83.87355f}},
    {{3232.0261f,569.16376f,97.53158f},{3203.6875f,548.84595f,98.50729f},{3206.0713f,513.54425f,99.3684f},{3234.5671f,489.96832f,99.47933f},
     {3265.446f,490.026f,98.423836f},{3287.5674f,503.39835f,97.645226f},{3288.8157f,549.16187f,96.70078f},{3264.5164f,568.97516f,95.97868f}},
    {{3196.095f,548.7049f,115.83286f},{3224.809f,573.8922f,116.08303f},{3270.8267f,572.1468f,112.77744f},{3295.5364f,547.12506f,109.66705f},
     {3296.5833f,503.22397f,106.95133f},{3254.0688f,489.25906f,108.92368f},{3223.111f,488.90338f,110.53484f},{3197.9263f,511.4375f,113.22937f}}};
static constexpr float kLanding[3][3]={{3249.75f,566.95184f,59.424007f},{3230.4963f,533.0001f,59.5598f},{3269.7134f,532.7908f,59.51278f}}; // Tenebron, Shadron, Vesperon
static constexpr float kTsunamiLeft[9]={476.f,484.f,492.f,524.f,532.f,540.f,572.f,580.f,588.f};
static constexpr float kTsunamiRight[6]={500.f,508.f,516.f,548.f,556.f,564.f};
static const float* landing(uint32_t entry){return entry==kShadron?kLanding[1]:entry==kVesperon?kLanding[2]:kLanding[0];}
static uint32_t patrolIndex(uint32_t entry){return entry==kVesperon?0:entry==kTenebron?1:2;}
static uint32_t dataOf(uint32_t entry){return entry==kTenebron?kDataTenebron:entry==kShadron?kDataShadron:kDataVesperon;}
};

// port 28860 boss_sartharion Northrend/ChamberOfAspects/ObsidianSanctum/boss_sartharion.cpp
// Sartharion. Reset summons the five Fire Cyclones and the two Safe Area triggers. The pull: Pyrobuffet on himself, his
// line; Cleave at 7 s (10 s), Flame Breath at 6 s (10 s), Tail Lash at 11 s (18 s); the lava waves at 20 s (25 s), a cyclone's
// lava strikes at 15 s (25 s; 1.4-2 s below 10 %), the Safe Areas despawned at 15 min. Each living drake not yet DONE is fully
// healed and called - Tenebron at 20 s, Shadron at 60 s, Vesperon at 120 s, each with his call line - and the drakes start their
// patrol above the island. Berserk at 30 %; below 10 % his soft-enrage line and every cyclone's strikes; a drake's death while
// called gives him Twilight Revenge; a slay line on characters (1 in 3), his death line; the drakes are despawned at his death
// and, if not DONE, at his evade. While the Gift of Twilight Fire holds (Shadron's acolyte alive) he takes no damage.
// Deviations (the generator refuses most of his auras):
//  * Pyrobuffet 56916 (8 s periodic Pyrobuffet 57557 at the characters in phase 1 outside the Safe Areas' 40 yd aura 56911) is
//    carried: every 8 s 57557's damage (3700-4300 fire) at each character farther than 40 yd from both Safe Area triggers; its
//    damage-taken aura is not kept. The 15-min enrage timer recasts the same aura (ScheduleEnrageTimer) and so adds nothing.
//  * Lava strikes: the cyclone's Cyclone Aura 57598 (10 s, every second 57578 at one character; spell_sartharion_lava_strike
//    then 57571, whose missile 57591 hits 4 yd and whose 57572 summons a Lava Blaze for 4 min) is carried as ten strikes a
//    second apart at a random character: 57591's damage (2000 fire) within 4 yd of the spot and a Lava Blaze there. 4.1899 the
//    first character hit joins volcanoBlows (Gonna Go When the Volcano Blows), cleared at his reset.
//  * Lava waves: the Flame Tsunamis are summoned and sent across as the reference does; Flame Tsunami's damage aura 57492 (every
//    0.8 s 57491: 2000 fire within 7 yd and its periodic part, spell_obsidian_sanctum_flame_tsunami's knockback and leap) is
//    carried as 57491's 2000 fire every 0.8 s at the characters within 7 yd of a moving tsunami; no knockback.
//  * Berserk 61632 (refused: an area aura on his allies) is carried as Berserk 26662 on himself; Twilight Revenge 60639, Will of
//    Sartharion 61254 and the Power of Tenebron / Shadron / Vesperon auras (61248 / 58105 / 61251) are refused and not kept.
//  * The twilight realm: Twilight Shift 57620 and the twilight portal (go 193988, ACTION_ADD_PORTAL / _CLEAR_PORTAL) are not
//    reproduced: the drakes' eggs, whelps, acolytes and disciples stand in the normal phase (the reference phases them to 16),
//    so they are fought where they appear. Twilight Torment 57935 / 58835 is refused and not cast.
//  * The achievement Volcano Blows (a per-character flag) is not kept; Twilight Assist / Duo / Zone (4.1871) and Less Is More
//    (the instance's player count) are. Flying is not shown: the drakes' patrol points carry the height.
struct PortSartharion : LocalBossAI {
    enum : uint32_t { kCleave=56909, kFlameBreath=56908, kTailLash=56910, kBerserkCarried=26662, kPyrobuffetDamage=57557,
                      kLavaStrikeDamage=57591, kTsunamiDamage=57491 };
    enum : uint8_t { kSayAggro=0, kSayBerserk=1, kSayCallShadron=3, kSayCallTenebron=4, kSayCallVesperon=5, kSayDeath=6,
                     kSayCyclone=7, kSaySlay=8, kWhisperLavaChurn=9, kSayLava=10 };
    enum : uint32_t { evCleave=10, evFlameBreath=11, evTailLash=12 };
    LocalBossEventMap extraEvents;
    enum : uint32_t { exSummonLava=13, exStartLava=14, exFinishLava=15, exLavaStrike=16, exBerserk=17, exCallTenebron=30,
                      exCallShadron=31, exCallVesperon=32 };
    bool usedBerserk=false,below11Pct=false,lavaMoving=false;
    uint8_t dragonsCount=0;
    /// 4.1637 AddLootMode(1 << dragonsCount) for each drake alive at the pull: LOOT_MODE_DEFAULT plus HARD_MODE_1..3.
    uint32_t lootMode() override {uint32_t m=1;for(uint8_t i=1;i<=dragonsCount;++i)m|=1u<<i;return m;}
    uint32_t pyroMs=0,tsunamiTickMs=0;
    struct Strikes { uint64_t cyclone=0; uint32_t left=0,nextMs=0; };
    std::vector<Strikes> strikes;
    using LocalBossAI::LocalBossAI;
    void summonStartingTriggers() {
        for(const auto& p:osdata::kCyclones)summon(osdata::kFireCyclone,p[0],p[1],p[2],p[3],kLocalSummonManual,0);
        for(const auto& p:osdata::kSafeAreas)summon(osdata::kSafeArea,p[0],p[1],p[2],p[3],kLocalSummonManual,0);
    }
    void reset() override {
        LocalBossAI::reset();
        if(me().dead||engaged())return;
        extraEvents.reset();strikes.clear();lavaMoving=false;
        clearCharacterCriteria(7326); // volcanoBlows.clear()
        summonStartingTriggers();
        usedBerserk=false;below11Pct=false;dragonsCount=0;pyroMs=0;tsunamiTickMs=0;
        twilightCriteria();
    }
    /// 4.1871 instance_obsidian_sanctum::CheckAchievementCriteriaMeet: Twilight Assist / Duo / Zone (10 and 25 player) while
    /// GetData(DATA_ACHIEVEMENT_DRAGONS_COUNT), the drakes alive at the pull, is at least 1 / 2 / 3.
    void twilightCriteria() {
        setInstanceCriteria(7328,7331,dragonsCount>=1);setInstanceCriteria(7329,7332,dragonsCount>=2);setInstanceCriteria(7330,7333,dragonsCount>=3);
    }
    void enterEvadeMode() override {
        LocalBossAI::enterEvadeMode();
        for(uint32_t data:{osdata::kDataTenebron,osdata::kDataVesperon,osdata::kDataShadron}) {
            if(bossState(data)==kLocalBossDone)continue;
            if(auto* d=instanceCreature(data))enterEvadeModeOf(*d); // DespawnOnEvade: the drake evades and is back at its spawn
        }
    }
    void doAction(int32_t action) override {
        if(action==osdata::kActionDrakeDied){} // Twilight Revenge 60639 is refused and not cast (see above)
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        pyroMs=8000; // Pyrobuffet 56916 (carried)
        talk(kSayAggro);
        events.schedule(evCleave,7000);events.schedule(evFlameBreath,6000);events.schedule(evTailLash,11000);
        extraEvents.schedule(exSummonLava,20000);extraEvents.schedule(exLavaStrike,15000);extraEvents.schedule(exBerserk,15*60000);
        for(uint32_t data:{osdata::kDataTenebron,osdata::kDataVesperon,osdata::kDataShadron}) {
            auto* d=instanceCreature(data);
            if(!osony::alive(d)||bossState(data)==kLocalBossDone)continue;
            d->health=d->maxHealth; // Full Heal 43978 (refused): the drake's health set to its maximum
            ++dragonsCount;
            if(data==osdata::kDataTenebron)extraEvents.schedule(exCallTenebron,20000);
            else if(data==osdata::kDataShadron)extraEvents.schedule(exCallShadron,60000);
            else extraEvents.schedule(exCallVesperon,120000);
        }
        twilightCriteria();
        if(dragonsCount) // Will of Sartharion 61254 refused (see above); instance->DoAction(ACTION_START_PATROL)
            for(uint32_t data:{osdata::kDataTenebron,osdata::kDataShadron,osdata::kDataVesperon})
                if(auto* d=instanceCreature(data);osony::alive(d)&&bossState(data)!=kLocalBossDone)doActionOf(*d,osdata::kActionStartPatrol);
    }
    void justDied(uint64_t) override {
        _justDied();
        talk(kSayDeath);
        for(uint32_t data:{osdata::kDataTenebron,osdata::kDataVesperon,osdata::kDataShadron})
            if(auto* d=instanceCreature(data);d&&!d->dead)despawnOrUnsummon(*d);
    }
    void killedUnit(uint64_t victim_) override {if(!urand(0,2)&&playerUnit(victim_))talk(kSaySlay);}
    void justSummoned(LocalRealmNpc& s) override {
        if(s.entry==osdata::kFireCyclone)moveRandomOf(s,5.f);
        summons.push_back(s.guid);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        // Gift of Twilight Fire 58766 (refused; the reference's DamageTaken zeroes the damage while it holds): Shadron's acolyte alive.
        for(auto* a:creaturesWithEntry(osdata::kAcolyteOfShadron))if(!a->dead){damage=0;return;}
        if(!usedBerserk&&healthBelowPctDamaged(30,damage)){doCastSelf(kBerserkCarried,true);usedBerserk=true;return;}
        if(!below11Pct&&healthBelowPctDamaged(10,damage)) {
            for(const auto id:summons)if(auto* m=g.npc(id);m&&m->entry==osdata::kFireCyclone&&!m->npcUnsummoned)startStrikes(*m);
            talk(kSayBerserk);
            below11Pct=true;
        }
    }
    void startStrikes(LocalRealmNpc& cyclone) {
        for(auto& s:strikes)if(s.cyclone==cyclone.guid){s.left=10;return;}
        strikes.push_back({cyclone.guid,10,1000});
    }
    /// Cyclone Aura 57598, carried: a strike a second for 10 s at a random character.
    void tickStrikes(uint32_t diff) {
        for(auto it=strikes.begin();it!=strikes.end();) {
            if(!it->left){it=strikes.erase(it);continue;}
            if(it->nextMs>diff){it->nextMs-=diff;++it;continue;}
            it->nextMs=1000;--it->left;
            const auto list=osony::instancePlayers(*this);
            if(!list.empty()) {
                const auto* t=list[urand(0,uint32_t(list.size()-1))];
                const float x=t->x,y=t->y,z=t->z;
                bool spawned=false;
                for(auto* p:list) {
                    if(distance2(p->x,p->y,p->z,x,y,z)>16.f)continue;
                    osony::carriedDamage(*this,*p,kLavaStrikeDamage,4,2000,2000);
                    if(spawned)continue;
                    spawned=true; // spell_sartharion_lava_strike's first hit: SetData(DATA_VOLCANO_BLOWS, its guid), the Lava Blaze
                    markCharacterCriteria(7326,p->guid);
                    summon(osdata::kLavaBlaze,x,y,z,0.f,kLocalSummonTimedOrDead,240000); // Lava Strike 57572 (Sartharion's cast only)
                }
            }
            ++it;
        }
    }
    void summonLavaWaves() {
        talk(kWhisperLavaChurn);
        extraEvents.schedule(exStartLava,3600);extraEvents.schedule(exFinishLava,11000);
        if(urand(0,1)==0)for(const float y:osdata::kTsunamiLeft)summon(osdata::kFlameTsunami,3211.0f,y,57.083332f,0.f,kLocalSummonTimed,13500);
        else for(const float y:osdata::kTsunamiRight)summon(osdata::kFlameTsunami,3286.0f,y,57.083332f,3.14f,kLocalSummonTimed,13500);
        // Flame Tsunami's visual 57494 on the wave's centre is presentation.
    }
    void sendLavaWaves(bool start) {
        lavaMoving=start;tsunamiTickMs=800;
        for(const auto id:summons) {
            auto* t=g.npc(id);if(!t||t->entry!=osdata::kFlameTsunami||t->npcUnsummoned)continue;
            if(start)g.npcMovePoint(*t,0,t->x<3250.f?3286.0f:3211.0f,t->y,t->z);
        }
    }
    void tickTsunamis(uint32_t diff) {
        if(!lavaMoving)return;
        if(tsunamiTickMs>diff){tsunamiTickMs-=diff;return;}
        tsunamiTickMs=800;
        std::vector<uint64_t> hit;
        for(const auto id:summons) {
            auto* t=g.npc(id);if(!t||t->entry!=osdata::kFlameTsunami||t->npcUnsummoned)continue;
            for(auto* p:osony::instancePlayers(*this))
                if(distance2(p->x,p->y,p->z,t->x,t->y,t->z)<=7.f*7.f&&std::find(hit.begin(),hit.end(),p->guid)==hit.end())
                    {hit.push_back(p->guid);osony::carriedDamage(*this,*p,kTsunamiDamage,4,2000,2000);}
        }
    }
    void tickPyrobuffet(uint32_t diff) {
        if(pyroMs>diff){pyroMs-=diff;return;}
        pyroMs=8000;
        std::vector<const LocalRealmNpc*> safe;
        for(const auto id:summons)if(auto* m=g.npc(id);m&&m->entry==osdata::kSafeArea&&!m->npcUnsummoned)safe.push_back(m);
        for(auto* p:osony::instancePlayers(*this)) {
            if(!(p->phaseMask&1u))continue; // the condition: characters in phase 1
            const bool inSafe=std::any_of(safe.begin(),safe.end(),[&](const LocalRealmNpc* s){return distance2(p->x,p->y,p->z,s->x,s->y,s->z)<=40.f*40.f;});
            if(!inSafe)osony::carriedDamage(*this,*p,kPyrobuffetDamage,4,3700,4300);
        }
    }
    void callDragon(uint32_t data,uint8_t line) {
        talk(line);
        if(auto* d=instanceCreature(data);osony::alive(d))doActionOf(*d,osdata::kActionCallDragon);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        extraEvents.update(diff);
        while(const uint32_t ev=extraEvents.execute()) {
            switch(ev) {
                case exSummonLava:talk(kSayLava);summonLavaWaves();extraEvents.repeat(25000);return;
                case exStartLava:sendLavaWaves(true);return;
                case exFinishLava:sendLavaWaves(false);return;
                case exCallTenebron:callDragon(osdata::kDataTenebron,kSayCallTenebron);break;
                case exCallShadron:callDragon(osdata::kDataShadron,kSayCallShadron);break;
                case exCallVesperon:callDragon(osdata::kDataVesperon,kSayCallVesperon);break;
                case exLavaStrike: {
                    talk(kSayCyclone);
                    std::vector<LocalRealmNpc*> cyc;
                    for(const auto id:summons)if(auto* m=g.npc(id);m&&m->entry==osdata::kFireCyclone&&!m->npcUnsummoned)cyc.push_back(m);
                    if(!cyc.empty())startStrikes(*cyc[urand(0,uint32_t(cyc.size()-1))]);
                    extraEvents.repeat(below11Pct?urand(1400,2000):25000);
                    break;
                }
                case exBerserk: {
                    const auto list=summons;
                    for(const auto id:list)if(auto* m=g.npc(id);m&&m->entry==osdata::kSafeArea&&!m->npcUnsummoned){despawnOrUnsummon(*m);std::erase(summons,id);}
                    break;
                }
                default:break;
            }
        }
        tickStrikes(diff);
        tickTsunamis(diff);
        tickPyrobuffet(diff);
        events.update(diff);
        scheduler.update(diff);
        if(casting())return;
        while(const uint32_t ev=events.execute()) {
            switch(ev) {
                case evCleave:doCastVictim(kCleave);events.repeat(10000);break;
                case evFlameBreath:doCastVictim(kFlameBreath);events.repeat(10000);break;
                case evTailLash:doCastSelf(kTailLash);events.repeat(18000);break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 30449 boss_sartharion_vesperon Northrend/ChamberOfAspects/ObsidianSanctum/boss_sartharion.cpp
// port 30451 boss_sartharion_shadron Northrend/ChamberOfAspects/ObsidianSanctum/boss_sartharion.cpp
// port 30452 boss_sartharion_tenebron Northrend/ChamberOfAspects/ObsidianSanctum/boss_sartharion.cpp
// port 30452 boss_sartharion_tenebron, 30451 boss_sartharion_shadron, 30449 boss_sartharion_vesperon
// Northrend/ChamberOfAspects/ObsidianSanctum/boss_sartharion.cpp
// the three twilight drakes (boss_sartharion_dragonAI and its three subclasses). Fought alone: their aggro line, their
// own encounter IN_PROGRESS, Shadow Breath at 10 s (17.5 s; its line 1 in 11), Shadow Fissure at a random target at 20 s
// (22.5 s), the portal at 15 s (Vesperon 30 s) with the portal whisper and special line, 2 s later the helpers: Tenebron's six
// Twilight Eggs (hatching 25 s later into Twilight Whelps, the eggs gone; again every 60 s), Shadron's Gift of Twilight Shadow
// and his Disciple, Vesperon's Twilight Torment and his Disciple (a disciple's death ends the drake's gift and opens the next
// portal 30 s later); their slay lines (1 in 3), their death lines and DONE. Called by Sartharion (ACTION_CALL_DRAGON): the
// respond line, the flight to their landing point, selectable and in combat with the zone there; their helpers are Sartharion's
// summons (Tenebron's eggs at the second egg set, Shadron's Acolyte with the Gift of Twilight Fire on Sartharion, Vesperon's
// Acolyte), no loot, and their death tells Sartharion (ACTION_DRAKE_DIED). Sartharion's pull with them alive starts their
// patrol: unselectable, flying their eight points in a circle until called.
// Deviations:
//  * Shadow Fissure 57579 (summons a Twilight Fissure 30641 whose trigger_periodic script is not ported) is carried: 5.1 s
//    after the cast the fissure's Void Blast 57581 damage (6188-8812 shadow) within 4 yd of the target's spot then.
//  * Gift of Twilight Shadow 57835 (refused: damage done and all-school immunity) is carried as the drake's immunity to all
//    schools while its disciple lives; on Sartharion the Gift of Twilight Fire is his damage set to zero (see his port).
//  * Twilight Torment 57935 / 58835 is refused and not cast; the twilight realm is not reproduced (see Sartharion).
//  * Full Heal 43978 at Sartharion's pull is the drake's health set to its maximum.
struct PortSartharionDrake : LocalBossAI {
    enum : uint32_t { kShadowBreath=57570, kVoidBlastCarried=57581 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayDeath=2, kSayBreath=3, kSayRespond=4, kSaySpecial=5, kWhisperPortal=6, kWhisperHelpers=7 };
    enum : uint32_t { evFissure=1, evBreath=2, evHatchEggs=3, evOpenPortal=4, evSpawnHelpers=5 };
    enum : uint32_t { exSpeech=34, exStartPatrol=7, exPatrolPoint=8 };
    LocalBossEventMap extraEvents;
    bool called=false,patrolling=false,flying=false;
    uint8_t patrolPoint=0;
    std::vector<uint64_t> whelps; // Tenebron's summons2
    using LocalBossAI::LocalBossAI;
    LocalRealmNpc* sartharion(){return instanceCreature(osdata::kDataSartharion);}
    bool sartharionInProgress(){return bossState(osdata::kDataSartharion)==kLocalBossInProgress;}
    void despawnWhelps(){for(const auto id:whelps)if(auto* m=g.npc(id);m&&!m->npcUnsummoned)despawnOrUnsummon(*m);whelps.clear();}
    void clearInstance() {
        events.reset();despawnSummons();
        if(entry==osdata::kTenebron)despawnWhelps();
        if(entry==osdata::kShadron||entry==osdata::kVesperon)applySchoolImmunity(127,false);
    }
    void reset() override {
        if(me().dead||engaged())return;
        LocalBossAI::reset();
        extraEvents.reset();
        clearInstance();
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
        setUnitFlag(kLocalUnitFlagImmuneToNpc,false);
        called=false;patrolling=false;flying=false;
        if(entry==osdata::kTenebron){events.schedule(evFissure,20000);events.schedule(evBreath,10000);events.schedule(evOpenPortal,15000);}
        else if(entry==osdata::kShadron){events.schedule(evFissure,20000);events.schedule(evBreath,10000);events.schedule(evOpenPortal,15000);}
        else {events.schedule(evFissure,20000);events.schedule(evBreath,10000);events.schedule(evOpenPortal,30000);}
    }
    void doAction(int32_t action) override {
        if(action==osdata::kActionCallDragon&&!called){called=true;extraEvents.reschedule(exSpeech,4000);}
        else if(action==osdata::kActionStartPatrol)extraEvents.schedule(exStartPatrol,500);
    }
    void moveInLineOfSight(uint64_t) override {} // the patrol and the flight to the landing point keep them from aggro (MoveInLineOfSight)
    void movementInform(uint32_t type,uint32_t point) override {
        if(type!=kLocalMotionPoint)return;
        if(point==osdata::kPointLanding) {
            setUnitFlag(kLocalUnitFlagNotSelectable,false);
            setUnitFlag(kLocalUnitFlagImmuneToNpc,false);
            flying=false;
            setInCombatWithZone();
        } else if(point>=100&&point<200)extraEvents.schedule(exPatrolPoint,100);
    }
    void justSummoned(LocalRealmNpc& s) override {
        // Transfer summons to Sartharion (his JustSummoned), Tenebron's eggs and whelps kept by him as the reference does.
        if(called&&sartharionInProgress())if(auto* sa=sartharion())if(auto* ai=g.bindAI(*sa,players()))ai->justSummoned(s);
        if(entry==osdata::kTenebron&&s.entry==osdata::kTwilightWhelp){whelps.push_back(s.guid);if(engaged())doZoneInCombat(&s);return;}
        summons.push_back(s.guid);
        if(engaged()&&s.entry!=osdata::kTwilightEgg)doZoneInCombat(&s);
    }
    void justEngagedWith(uint64_t) override {
        doZoneInCombat();
        talk(kSayAggro);
        if(!called||!sartharionInProgress())setBossState(osdata::dataOf(entry),kLocalBossInProgress);
        if(called)if(const uint64_t t=selectTarget(Select::MaxThreat,0,500.f,true,false))attackStart(me(),t);
    }
    bool lootAllowed() override {return !called&&bossState(osdata::kDataSartharion)!=kLocalBossDone;}
    void justDied(uint64_t) override {
        events.reset();
        if(!called){despawnSummons();if(entry==osdata::kTenebron)despawnWhelps();}
        talk(kSayDeath);
        if(entry==osdata::kShadron&&called){} // Gift of Twilight Fire on Sartharion: carried by his acolyte check
        if(!called||!sartharionInProgress())setBossState(osdata::dataOf(entry),kLocalBossDone);
        if(!called)clearInstance();
        else if(auto* sa=sartharion())doActionOf(*sa,osdata::kActionDrakeDied);
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_)&&!urand(0,2))talk(kSaySlay);}
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        if(entry==osdata::kTenebron)return;
        if(s.entry!=osdata::kDiscipleOfShadron&&s.entry!=osdata::kDiscipleOfVesperon&&s.entry!=osdata::kAcolyteOfShadron&&s.entry!=osdata::kAcolyteOfVesperon)return;
        if(!called){clearInstance();}
        events.schedule(evOpenPortal,30000);
    }
    void startFlight() {
        setUnitFlag(kLocalUnitFlagNotSelectable,true);flying=true;patrolling=true;patrolPoint=0;
        extraEvents.schedule(exPatrolPoint,100);
    }
    void handleExtra(uint32_t ev) {
        if(ev==exSpeech) {
            talk(kSayRespond);
            extraEvents.cancel(exPatrolPoint);patrolling=false;flying=true;
            const float* l=osdata::landing(entry);
            movePoint(osdata::kPointLanding,l[0],l[1],l[2]);
        } else if(ev==exStartPatrol)startFlight();
        else if(ev==exPatrolPoint) {
            if(engaged()||!patrolling)return;
            const auto& p=osdata::kPatrol[osdata::patrolIndex(entry)][patrolPoint];
            movePoint(100+patrolPoint,p[0],p[1],p[2]);
            patrolPoint=uint8_t((patrolPoint+1)%8);
        }
    }
    void shadowFissure() {
        const uint64_t t=selectTarget(Select::Random);
        float x,y,z;if(!t||!unitPosition(t,x,y,z))return;
        scheduler.schedule(5100,[this,x,y,z](LocalTaskContext&){osony::carriedDamageAround(*this,x,y,z,4.f,kVoidBlastCarried,32,6188,8812);});
    }
    void spawnHelpers() {
        talk(entry==osdata::kTenebron?kWhisperPortal:kWhisperHelpers); // WHISPER_HATCH_EGGS = 6, WHISPER_SUMMON_DICIPLE = 7
        if(entry==osdata::kTenebron) {
            for(const auto& p:osdata::kTenebronEggs[called?1:0])summon(osdata::kTwilightEgg,p[0],p[1],p[2],p[3],kLocalSummonTimedOutOfCombat,60000);
            events.schedule(evHatchEggs,25000);
        } else if(entry==osdata::kShadron) {
            if(!called)applySchoolImmunity(127,true); // Gift of Twilight Shadow 57835, carried; on Sartharion the Gift of Twilight Fire
            summon(called?osdata::kAcolyteOfShadron:osdata::kDiscipleOfShadron,me().x,me().y,me().z,me().orientation,kLocalSummonCorpseTimed,600000);
        } else {
            // Twilight Torment 57935 / 58835 refused (see above)
            summon(called?osdata::kAcolyteOfVesperon:osdata::kDiscipleOfVesperon,me().x,me().y,me().z,me().orientation,kLocalSummonCorpseTimed,600000);
        }
    }
    void hatchEggs() {
        for(const auto id:whelps)if(auto* m=g.npc(id);m&&!m->npcUnsummoned)despawnOrUnsummon(*m);
        whelps.clear();
        std::vector<LocalRealmNpc*> eggs;
        for(const auto id:summons)if(auto* m=g.npc(id);m&&m->entry==osdata::kTwilightEgg&&!m->dead&&!m->npcUnsummoned)eggs.push_back(m);
        for(auto* egg:eggs)summon(osdata::kTwilightWhelp,egg->x,egg->y,egg->z,egg->orientation,kLocalSummonTimedOutOfCombat,60000);
        for(auto* egg:eggs)doActionOf(*egg,osdata::kActionSwitchPhase);
    }
    void executeEvent(uint32_t ev) override {
        switch(ev) {
            case evBreath:if(!urand(0,10))talk(kSayBreath);doCastVictim(kShadowBreath);events.repeat(17500);break;
            case evFissure:shadowFissure();events.repeat(22500);break;
            case evOpenPortal:
                talk(kWhisperPortal);talk(kSaySpecial);
                events.schedule(evSpawnHelpers,2000);
                if(entry==osdata::kTenebron)events.repeat(60000);
                break;
            case evSpawnHelpers:spawnHelpers();break;
            case evHatchEggs:hatchEggs();break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        extraEvents.update(diff);
        while(const uint32_t ev=extraEvents.execute())handleExtra(ev);
        if(flying)return;
        if(!updateVictim())return;
        scheduler.update(diff);
        events.update(diff);
        if(casting())return;
        while(const uint32_t ev=events.execute()){executeEvent(ev);if(casting())return;}
        doMeleeAttackIfReady();
    }
};

// port 30882 npc_twilight_summon Northrend/ChamberOfAspects/ObsidianSanctum/boss_sartharion.cpp
// port 30890 npc_twilight_summon Northrend/ChamberOfAspects/ObsidianSanctum/boss_sartharion.cpp
// port 30882 / 30890 npc_twilight_summon Northrend/ChamberOfAspects/ObsidianSanctum/boss_sartharion.cpp
// the Twilight Egg (stunned, no attack; despawned on ACTION_SWITCH_PHASE) and the Twilight Whelp (in combat with the
// zone at its reset, Fade Armor at its victim every 15 s from a random 0-15 s start).
// Deviation: Fade Armor 60708's stack count on a repeat (Aura::ModStackAmount) is the realm's one application per caster.
struct PortTwilightSummon : LocalCreatureAI {
    enum : uint32_t { kFadeArmor=60708 };
    uint32_t fadeArmorMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        fadeArmorMs=urand(0,15000);
        if(entry==osdata::kTwilightEgg){setCombatMovement(false);setReactState(0);}
        else setInCombatWithZone();
    }
    void doAction(int32_t action) override {if(action==osdata::kActionSwitchPhase)despawnOrUnsummon(me());}
    void updateAI(uint32_t diff) override {
        if(entry==osdata::kTwilightEgg||!updateVictim())return;
        fadeArmorMs+=diff;
        if(fadeArmorMs>=15000){doCastVictim(kFadeArmor);fadeArmorMs=0;}
        doMeleeAttackIfReady();
    }
};
