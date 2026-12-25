// boss ports: Icecrown Citadel part 2 (map 631) - the Plagueworks: boss_festergut with npc_stinky_icc
// (boss_festergut.cpp), boss_rotface with npc_little_ooze, npc_big_ooze and npc_precious_icc (boss_rotface.cpp),
// boss_professor_putricide with npc_volatile_ooze and npc_gas_cloud (boss_professor_putricide.cpp); the Crimson Hall:
// boss_prince_keleseth_icc, boss_prince_taldaram_icc, boss_prince_valanar_icc with npc_blood_queen_lana_thel (the
// council's intro), npc_dark_nucleus, npc_ball_of_flame and npc_kinetic_bomb (boss_blood_prince_council.cpp), and
// boss_blood_queen_lana_thel (boss_blood_queen_lana_thel.cpp).
//
// The encounter states and doors are the generated instance tables (instance_icecrown_citadel's DoorData and
// SetBossNumber; Prince Valanar is the council's boss creature). What instance_icecrown_citadel adds and is kept here:
// CheckRequiredBosses - Festergut, Rotface and Professor Putricide need the Lower Spire (Lord Marrowgar, Lady Deathwhisper,
// Deathbringer Saurfang) done, Putricide also Festergut and Rotface; the Blood Prince Council needs the Lower Spire,
// Blood-Queen Lana'thel also the council. Deviation (as in part 1): the Icecrown Gunship Battle's DONE is not asked for,
// the gunship cannot run locally. Not kept: the achievements (Flu Shot Shortage, Dances with Oozes, Nausea, Heartburn and
// Orb Whisperer, Once Bitten Twice Shy), the Residue Rendezvous and Shadowmourne quest credits, the Light's Hammer teleport
// of a refused pull (the boss only evades). The heroic and 25-man branches are kept where each port names them (4.1871 -
// 4.1899: the target counts, Shadow Prison, Unbound Plague, the balcony's Malleable Goo and Vile Gas).
//
// Spells the generator refuses are carried by the ports, each named where it is: the damage of a refused spell is dealt as
// that spell's damage (Impl::npcAuraDamage, the spell's school mask and its Spell.dbc base points and die sides), at the
// targets its implicit targets would pick, with no aura, slow, knockback or visual of its own.

// Residue Rendezvous (24873 10-man; 24878 is the 25-man one): the Orange (72144) and Green (72145) Blight Residue
// dummy auras, 30 min each (Spell.dbc), kept per character as their expiry on the authority clock - Festergut's Gaseous
// Blight ticks (spell_festergut_gaseous_blight) give the orange one, Rotface's Slime Spray hits (spell_rotface_*: 69507)
// the green one, each to a character with the quest incomplete; Alchemist Adrianna's Harvest Blight Specimen reads and
// removes them. Not shown on the character (an aura the client is not sent).
std::map<uint64_t,std::array<uint64_t,2>> iccBlightResidue;
bool iccResidue(uint64_t player,uint8_t kind){const auto it=iccBlightResidue.find(player);return it!=iccBlightResidue.end()&&it->second[kind]>authorityClockMs;}
void iccGiveResidue(uint64_t player,uint8_t kind){iccBlightResidue[player][kind]=authorityClockMs+1800000;}
struct icc2 { // a struct: these helpers are members of LocalGameplay::Impl
static constexpr uint32_t kFestergut=36626,kRotface=36627,kPutricide=36678,kStinky=37025,kPrecious=37217,kLittleOoze=36897,
                          kBigOoze=36899,kVolatileOoze=37697,kGasCloud=37562,kOozePuddle=37690,kGasBomb=38159,kPlaguedZombie=38104,
                          kMadScientistStalker=37824,kValanar=37970,kKeleseth=37972,kTaldaram=37973,kLanaIntro=38004,
                          kDarkNucleus=38369,kBallOfFlame=38332,kBallOfInferno=38451,kKineticBombTarget=38458,kKineticBomb=38454,
                          kShockVortex=38422,kLanaThel=37955;
static constexpr uint32_t kBossMarrowgar=0,kBossDeathwhisper=1,kBossSaurfang=3,kBossFestergut=4,kBossRotface=5,kBossPutricide=6,
                          kBossCouncil=7,kBossLanaThel=8;
static constexpr uint32_t kBerserk=26662,kBerserk2=47008;
/// CheckLowerSpire without the gunship (see the header).
static bool lowerSpireDone(LocalCreatureAI& ai) {
    return ai.bossState(kBossMarrowgar)==kLocalBossDone&&ai.bossState(kBossDeathwhisper)==kLocalBossDone&&ai.bossState(kBossSaurfang)==kLocalBossDone;
}
static LocalRealmNpc* first(LocalCreatureAI& ai,uint32_t entry) {
    for(auto* m:ai.creaturesWithEntry(entry))if(icc::alive(m))return m;
    return nullptr;
}
/// A refused spell's damage at every character within `radius` of a point (2D, 10 yd of height).
static void damageAround(LocalCreatureAI& ai,float x,float y,float z,float radius,uint32_t spell,uint32_t school,uint32_t lo,uint32_t hi) {
    for(auto* p:icc::instancePlayers(ai))
        if(distance2(p->x,p->y,0.f,x,y,0.f)<=radius*radius&&std::fabs(p->z-z)<10.f)icc::carriedDamage(ai,*p,spell,school,lo,hi);
}
/// Up to n random characters of the instance passing `ok`.
template<class Fn> static std::vector<LocalRealmPlayer*> randomPlayers(LocalCreatureAI& ai,size_t n,Fn ok) {
    std::vector<LocalRealmPlayer*> c;
    for(auto* p:icc::instancePlayers(ai))if(ok(*p))c.push_back(p);
    for(size_t i=0;i+1<c.size();++i)std::swap(c[i],c[i+ai.urand(0,uint32_t(c.size()-1-i))]);
    if(c.size()>n)c.resize(n);
    return c;
}
static uint32_t lo32(uint64_t v){return uint32_t(v&0xffffffffu);}
static uint32_t hi32(uint64_t v){return uint32_t(v>>32);}
};

/// 4.1584 a timed patch of a refused persistent spell: every `periodMs` the characters within `radius` take the spell.
struct LocalIccPatch { float x,y,z,radius; uint32_t leftMs,tickMs,periodMs,spell,school,lo,hi; };
static void localIccPatchesUpdate(LocalCreatureAI& ai,std::vector<LocalIccPatch>& patches,uint32_t diff) {
    for(auto& p:patches) {
        p.leftMs=p.leftMs>diff?p.leftMs-diff:0;
        if(p.tickMs>diff){p.tickMs-=diff;continue;}
        p.tickMs=p.periodMs;
        icc2::damageAround(ai,p.x,p.y,p.z,p.radius,p.spell,p.school,p.lo,p.hi);
    }
    std::erase_if(patches,[](const LocalIccPatch& p){return !p.leftMs;});
}

// ================================================================ Festergut

// port 36626 boss_festergut Northrend/IcecrownCitadel/boss_festergut.cpp
/// 4.1584 boss_festergut (BossAI). The pull needs the Plagueworks' requirements (CheckRequiredBosses, else he evades); the
/// aggro line, zone combat, Professor Putricide's ACTION_FESTERGUT_COMBAT. Berserk 47008 with the line at 5 min. Inhale
/// Blight at 25-30 s, then every 34 s: the blight on him is removed; at the fourth inhale (three inhaled) the warning, the
/// line and Pungent Blight, the inhale count reset and Gas Spore rescheduled to 20-25 s; else Inhale Blight 69165 is cast and
/// the next smaller Gaseous Blight follows (none after the third). Gas Spore at 20-25 s (40-45 s): both emotes, two random
/// characters, Vile Gas delayed to at least 20 s. Vile Gas at 30-40 s (28-35 s): a random character 5 yd or more away when
/// at least three are, else anyone. Gastric Bloat on his victim at 12.5-15 s (15-17.5 s). Slay and death lines; his death
/// tells Putricide (ACTION_FESTERGUT_DEATH); his evade makes Putricide evade; reaching home sets FAIL.
/// Deviations:
///  * Gaseous Blight 69157 / 69162 / 69164 (periodic triggers of 69159 / 69161 / 69163, applied by Putricide's Release
///    Gas) are carried: every 2 s every character in the instance takes the stage's shadow damage (3900-4100, 1950-2050,
///    975-1025). The stage starts at the largest when Putricide reaches his watch point and is back at the largest after
///    each Pungent Blight (Putricide's ACTION_FESTERGUT_GAS). Inhaled Blight's stacks (69166) are not shown and do not
///    change his damage or speed.
///  * Pungent Blight 69195 (spell_festergut_pungent_blight) is carried: after its 3 s cast every character takes 42900-
///    45100 shadow, loses Inoculated, and he emotes (EMOTE_PUNGENT_BLIGHT).
///  * Gas Spore 69278 / Blighted Spores 69290 (spell_festergut_blighted_spores_aura) are carried: 12 s after the cast each
///    spore explodes - every character within 8 yd of the spore's carrier takes 69290's 1950-2050 shadow six times, once a
///    second, and when the last tick lands gains a stack of Inoculated (at most one stack per 10 s, three at most).
///    Inoculated 69291 is the port's count per character (120 s): -25 % of the carried shadow damage per stack.
///  * Vile Gas 69240 is carried: three ticks of 3900-4100 nature/shadow, 2 s apart, at the characters within 8 yd of where
///    the target stood.
///  * Gastric Bloat 72219 (spell_festergut_gastric_bloat) is carried: 9750-10250 nature/shadow on his victim and a stack
///    (100 s); at ten stacks the stacks go and Gastric Explosion 72227 deals 29250-30750 to every character within 10 yd.
///  * 4.1899 heroic: EVENT_FESTERGUT_GOO at 15-20 s (15-20 s) - Putricide's Malleable Goo 72296 at a random character that
///    is not the tank, carried like his own: 2 s later 72873 / 72874's 19500-20500 / 23400-24600 nature/shadow within 5 yd of
///    where it stood (dealt by Festergut's port); no attack-speed slow.
struct PortFestergut : LocalBossAI {
    enum : uint8_t { kSayStinkyDead=0, kSayAggro=1, kEmoteGasSpore=2, kEmoteWarnGasSpore=3, kSayPungentBlight=4,
                     kEmoteWarnPungentBlight=5, kEmotePungentBlight=6, kSayKill=7, kSayBerserk=8, kSayDeath=9 };
    enum : uint32_t { evBerserk=1, evInhaleBlight=2, evVileGas=3, evGasSpore=4, evGastricBloat=5, evPungentDone=6, evSporesExplode=7, evVileTick=8,
                      evGoo=9, evGooLand=10 };
    static constexpr int32_t kActionStinkyDied=-3662601,kActionBlightStart=-3662602;
    float gooX=0,gooY=0,gooZ=0;
    static constexpr uint32_t kBlightCarried[3]={69159,69161,69163},kBlightLo[3]={3900,1950,975},kBlightHi[3]={4100,2050,1025};
    struct Inoc { uint8_t stacks=0; uint32_t leftMs=0,sinceMs=100000; };
    std::unordered_map<uint64_t,Inoc> inoculated;
    std::unordered_map<uint64_t,std::pair<uint8_t,uint32_t>> bloat; // stacks, ms left
    std::vector<uint64_t> spores;
    struct Spore { float x,y,z; uint32_t ticks,tickMs; };
    std::vector<std::pair<uint64_t,Spore>> exploding;
    float vileX=0,vileY=0,vileZ=0; uint32_t vileTicks=0;
    uint8_t inhale=0,blightStage=3;
    uint32_t blightTickMs=2000;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        if(engaged()||me().dead)return;
        inhale=0;blightStage=3;inoculated.clear();bloat.clear();spores.clear();exploding.clear();vileTicks=0;maxInoculatedStack=0;
    }
    uint8_t maxInoculatedStack=0; // 4.1899 _maxInoculatedStack
    uint32_t getData(uint32_t type) override {return type==69291u?maxInoculatedStack:0u;} // DATA_INOCULATED_STACK
    LocalRealmNpc* putricide(){return icc2::first(*this,icc2::kPutricide);}
    void justEngagedWith(uint64_t) override {
        if(!icc2::lowerSpireDone(*this)){enterEvadeModeOf(me());return;} // CheckRequiredBosses
        events.schedule(evBerserk,300000);events.schedule(evInhaleBlight,urand(25000,30000));
        events.schedule(evGasSpore,urand(20000,25000));events.schedule(evVileGas,urand(30000,40000),1);
        events.schedule(evGastricBloat,urand(12500,15000));
        if(isHeroic())events.schedule(evGoo,urand(15000,20000)); // 4.1899 IsHeroic(): EVENT_FESTERGUT_GOO
        talk(kSayAggro);_justEngagedWith();
        if(auto* p=putricide())doActionOf(*p,-3667801); // ACTION_FESTERGUT_COMBAT
    }
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);blightStage=3;if(auto* p=putricide())doActionOf(*p,-3667802);}
    void enterEvadeMode() override {
        LocalBossAI::enterEvadeMode();
        if(auto* p=putricide())enterEvadeModeOf(*p);
    }
    void justReachedHome() override {setBossState(icc2::kBossFestergut,kLocalBossFail);}
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSayKill);}
    void doAction(int32_t action) override {
        if(action==kActionStinkyDied&&!me().dead)talk(kSayStinkyDead);
        else if(action==kActionBlightStart&&engaged()){blightStage=0;blightTickMs=2000;}
    }
    uint32_t inoculatedDamage(uint64_t p,uint32_t raw) {
        const auto it=inoculated.find(p);
        if(it==inoculated.end()||!it->second.leftMs)return raw;
        return raw*uint32_t(4-std::min<uint8_t>(it->second.stacks,3))/4u;
    }
    void shadowDamage(LocalRealmPlayer& p,uint32_t spell,uint32_t lo,uint32_t hi) {
        icc::carriedDamage(*this,p,spell,32,inoculatedDamage(p.guid,urand(lo,hi)));
    }
    void timers(uint32_t diff) {
        for(auto& [id,v]:inoculated){v.leftMs=v.leftMs>diff?v.leftMs-diff:0;v.sinceMs+=diff;}
        for(auto& [id,v]:bloat)v.second=v.second>diff?v.second-diff:0;
        std::erase_if(bloat,[](const auto& e){return !e.second.second;});
        if(blightStage<3) {
            if(blightTickMs>diff)blightTickMs-=diff;
            else {
                blightTickMs+=2000-diff;
                for(auto* p:icc::instancePlayers(*this)) {
                    shadowDamage(*p,kBlightCarried[blightStage],kBlightLo[blightStage],kBlightHi[blightStage]);
                    // spell_festergut_gaseous_blight: Orange Blight Residue; P15 the quest of the map's size (Is25ManRaid() ?
                    // QUEST_RESIDUE_RENDEZVOUS_25 24878 : _10 24873, boss_festergut.cpp:389).
                    if(localQuestIncomplete(*p,is25ManRaid()?24878u:24873u))g.iccGiveResidue(p->guid,0);
                }
            }
        }
        for(auto& [carrier,s]:exploding) {
            if(s.tickMs>diff){s.tickMs-=diff;continue;}
            s.tickMs=1000;
            if(auto* c=playerUnit(carrier)){s.x=c->x;s.y=c->y;s.z=c->z;}
            for(auto* p:icc::instancePlayers(*this)) {
                if(distance2(p->x,p->y,0.f,s.x,s.y,0.f)>64.f)continue;
                shadowDamage(*p,69290,1950,2050);
                if(s.ticks==1) { // AfterEffectRemove: Inoculated, one stack per 10 s
                    auto& in=inoculated[p->guid];
                    if(in.leftMs&&in.sinceMs<10000)continue;
                    in.stacks=uint8_t(std::min<int>(in.leftMs?in.stacks+1:1,3));in.leftMs=120000;in.sinceMs=0;
                    maxInoculatedStack=std::max(maxInoculatedStack,in.stacks); // SetData(DATA_INOCULATED_STACK)
                }
            }
            --s.ticks;
        }
        std::erase_if(exploding,[](const auto& e){return !e.second.ticks;});
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        timers(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evBerserk:doCastSelf(icc2::kBerserk2,true);talk(kSayBerserk);break;
                case evInhaleBlight:
                    blightStage=3;
                    if(inhale==3) {
                        talk(kEmoteWarnPungentBlight);talk(kSayPungentBlight);
                        holdChase(true);events.schedule(evPungentDone,3000); // Pungent Blight's cast
                        inhale=0;
                        events.reschedule(evGasSpore,urand(20000,25000));
                    } else {
                        doCastSelf(69165);
                        ++inhale;
                        if(inhale<3)blightStage=inhale;
                    }
                    events.repeat(34000);
                    break;
                case evPungentDone:
                    holdChase(false);
                    for(auto* p:icc::instancePlayers(*this)){shadowDamage(*p,69195,42900,45100);inoculated.erase(p->guid);}
                    talk(kEmotePungentBlight);
                    if(auto* p=putricide())doActionOf(*p,-3667803); // ACTION_FESTERGUT_GAS
                    blightStage=0;blightTickMs=2000;
                    break;
                case evGasSpore: {
                    talk(kEmoteWarnGasSpore);talk(kEmoteGasSpore);
                    spores.clear();
                    for(auto* p:icc2::randomPlayers(*this,raidMode<uint32_t>(2,3,2,3),[](const LocalRealmPlayer&){return true;}))spores.push_back(p->guid); // 4.1707 RAID_MODE<int32>(2, 3, 2, 3)
                    events.schedule(evSporesExplode,12000);
                    events.repeat(urand(40000,45000));
                    events.delayEventsToMax(20000,1);
                    break;
                }
                case evSporesExplode:
                    for(const auto s:spores)if(auto* p=playerUnit(s))exploding.push_back({s,{p->x,p->y,p->z,6,0}});
                    spores.clear();
                    break;
                case evVileGas: {
                    auto far=icc2::randomPlayers(*this,64,[&](const LocalRealmPlayer& p){return distance2(p.x,p.y,p.z,me().x,me().y,me().z)>=25.f;});
                    auto pick=far.size()>=raidMode<uint32_t>(3,8,3,8)?far:icc2::randomPlayers(*this,1,[](const LocalRealmPlayer&){return true;}); // 4.1707 minTargets RAID_MODE<uint32>(3, 8, 3, 8)
                    if(!pick.empty()){vileX=pick[0]->x;vileY=pick[0]->y;vileZ=pick[0]->z;vileTicks=3;events.schedule(evVileTick,2000);}
                    events.repeat(urand(28000,35000));
                    break;
                }
                case evVileTick:
                    if(vileTicks){icc2::damageAround(*this,vileX,vileY,vileZ,8.f,69240,40,3900,4100);if(--vileTicks)events.repeat(2000);}
                    break;
                case evGoo: { // 4.1899 NonTankTargetSelector
                    const uint64_t v=victim();
                    auto t=icc2::randomPlayers(*this,1,[&](const LocalRealmPlayer& p){return p.guid!=v;});
                    if(!t.empty()&&putricide()){gooX=t[0]->x;gooY=t[0]->y;gooZ=t[0]->z;events.schedule(evGooLand,2000);}
                    events.repeat(urand(15000,20000));
                    break;
                }
                case evGooLand:
                    if(spawnMode()==3)icc2::damageAround(*this,gooX,gooY,gooZ,5.f,72874,40,23400,24600);
                    else icc2::damageAround(*this,gooX,gooY,gooZ,5.f,72873,40,19500,20500);
                    break;
                case evGastricBloat:
                    if(auto* v=playerUnit(victim())) {
                        icc::carriedDamage(*this,*v,72219,40,9750,10250);
                        auto& b=bloat[v->guid];
                        b.first=uint8_t(b.second?b.first+1:1);b.second=100000;
                        // P20 spell_festergut_gastric_bloat: at ten stacks the character casts Gastric Explosion (72227) at itself -
                        // EFFECT_0 the damage around, EFFECT_1 INSTAKILL at the caster: its SMSG_SPELLINSTAKILLLOG and its death.
                        if(b.first>=10){bloat.erase(v->guid);icc2::damageAround(*this,v->x,v->y,v->z,10.f,72227,40,29250,30750);
                            if(!v->dead&&v->health&&g.instakillLog(*v,v->guid,72227u,*v))g.killPlayerByScript(*v,players(),v->guid,v->health);}
                    }
                    events.repeat(urand(15000,17500));
                    break;
                default:break;
            }
            if(casting())return;
        }
        if(events.has(evPungentDone))return;
        doMeleeAttackIfReady();
    }
};

// port 37025 npc_stinky_icc Northrend/IcecrownCitadel/boss_festergut.cpp
/// 4.1584 npc_stinky_icc (ScriptedAI): at its pull Plague Stench 71805 on itself, Decimate at 20-25 s (20-25 s), Mortal
/// Wound 71127 on its victim every 1.5-2.5 s. Its death: Festergut's line when he lives.
/// Deviation: Decimate 71123 (spell_gen_decimate's script effect) is carried - every character within 30 yd of it that is
/// above 15 % health loses health down to 15 % (as physical damage).
struct PortStinkyIcc : LocalCreatureAI {
    enum : uint32_t { evDecimate=1, evMortalWound=2 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();}
    void justEngagedWith(uint64_t) override {
        doCastSelf(71805,true);
        events.schedule(evDecimate,urand(20000,25000));events.schedule(evMortalWound,urand(1500,2500));
    }
    void justDied(uint64_t) override {if(auto* f=icc2::first(*this,icc2::kFestergut))doActionOf(*f,PortFestergut::kActionStinkyDied);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evDecimate:
                for(auto* p:icc::instancePlayers(*this)) {
                    if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)>900.f)continue;
                    const uint32_t floor=uint32_t(uint64_t(p->maxHealth)*15u/100u);
                    if(p->health>floor)g.soloUnscaledHit([&]{icc::carriedDamage(*this,*p,71123,1,p->health-floor);}); /* Solo-Balance: a share of health or an already scaled amount, never scaled again */
                }
                events.repeat(urand(20000,25000));
                break;
            case evMortalWound:doCastVictim(71127);events.repeat(urand(1500,2500));break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// ================================================================ Rotface

// port 36627 boss_rotface Northrend/IcecrownCitadel/boss_rotface.cpp
/// 4.1584 boss_rotface (BossAI). The pull needs the Plagueworks' requirements; Slime Spray at 20 s (20 s), Hasten
/// Infections every 90 s (the infection timer 2 s shorter, down to 8 s), Mutated Infection at 14 s (then the infection
/// timer, starting at 14 s), Ooze Flood every 25 s (Putricide's line), the aggro line, zone combat and Putricide's
/// ACTION_ROTFACE_COMBAT. His summons are despawned while he is out of combat. Slay and death lines; his death tells
/// Putricide (ACTION_ROTFACE_DEATH); his evade makes Putricide evade; reaching home sets FAIL.
/// Deviations:
///  * Slime Spray 69508 (channel of 69507 at the Ooze Spray Stalker) is carried: he faces a random character that is not
///    his victim and stands still for 5 s; every second every character in a 60-degree cone within 20 yd of that facing
///    takes 69507's 5363-5637 nature/shadow. The stalker 37986 is not summoned; his line is said at the first tick.
///  * Mutated Infection 69674 (spell_rotface_mutated_infection) is carried: a random character that is not his victim and
///    not infected (his emote names it) takes 3413-3587 nature/shadow every second for 12 s; when it ends the Little Ooze
///    36897 appears at the character (69706's summon, here made by his port) and attacks it. It cannot be dispelled early.
///  * Ooze Flood (69782 / 69796 / 69798 / 69801 on the Puddle Stalkers) is not carried: only Putricide's line is spoken.
///  * 4.1899 heroic: EVENT_ROTFACE_VILE_GAS at 15-20 s (15-20 s) - Putricide's Vile Gas 69240 (73019 / 73020) at a random
///    character 5 yd or more away when at least RAID_MODE 3 / 8 are, else anyone; carried as Festergut's: three ticks 2 s
///    apart of 4753-4997 / 6180-6496 nature/shadow within 8 yd of where it stood (dealt by Rotface's port).
struct PortRotface : LocalBossAI {
    enum : uint8_t { kSayPreciousDies=0, kSayAggro=1, kEmoteSlimeSpray=2, kSaySlimeSpray=3, kSayUnstableExplosion=5,
                     kSayKill=6, kSayDeath=8, kEmoteMutatedInfection=9 };
    enum : uint32_t { evSlimeSpray=1, evHastenInfections=2, evMutatedInfection=3, evOozeFlood=4, evSprayTick=5, evVileGas=6, evVileTick=7 };
    float vileX=0,vileY=0,vileZ=0; uint32_t vileTicks=0;
    static constexpr int32_t kActionPreciousDied=-3662701,kActionUnstableExplosion=-3662702;
    uint32_t infectionCooldown=14000,sprayTicks=0;
    float sprayFacing=0.f;
    struct Infection { uint32_t leftMs,tickMs; };
    std::unordered_map<uint64_t,Infection> infected;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        if(engaged()||me().dead)return;
        infectionCooldown=14000;sprayTicks=0;infected.clear();vileTicks=0;
        despawnOozes();
    }
    void despawnOozes(){for(const uint32_t e:{icc2::kLittleOoze,icc2::kBigOoze})for(auto* o:creaturesWithEntry(e))despawnOrUnsummon(*o);}
    LocalRealmNpc* putricide(){return icc2::first(*this,icc2::kPutricide);}
    void justEngagedWith(uint64_t) override {
        if(!icc2::lowerSpireDone(*this)){enterEvadeModeOf(me());return;}
        events.reset();
        events.schedule(evSlimeSpray,20000);events.schedule(evHastenInfections,90000);
        events.schedule(evMutatedInfection,14000);events.schedule(evOozeFlood,8000);
        if(isHeroic())events.schedule(evVileGas,urand(15000,20000)); // 4.1899 IsHeroic(): EVENT_ROTFACE_VILE_GAS
        talk(kSayAggro);_justEngagedWith();
        if(auto* p=putricide())doActionOf(*p,-3667804); // ACTION_ROTFACE_COMBAT
        setInstanceCriteria(12984,12966,true);setInstanceCriteria(12985,12983,true); // 4.1895 DATA_OOZE_DANCE_ACHIEVEMENT true (Dances with Oozes)
    }
    void justDied(uint64_t) override {infected.clear();despawnOozes();_justDied();talk(kSayDeath);if(auto* p=putricide())doActionOf(*p,-3667805);}
    void justReachedHome() override {setBossState(icc2::kBossRotface,kLocalBossFail);}
    void justSummoned(LocalRealmNpc& s) override {
        if(!me().dead&&engaged())summons.push_back(s.guid);
        else despawnOrUnsummon(s);
    }
    void enterEvadeMode() override {
        holdChase(false);
        LocalBossAI::enterEvadeMode();
        if(auto* p=putricide())enterEvadeModeOf(*p);
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSayKill);}
    void doAction(int32_t action) override {
        if(action==kActionPreciousDied&&!me().dead)talk(kSayPreciousDies);
        else if(action==kActionUnstableExplosion&&!me().dead)talk(kSayUnstableExplosion);
    }
    void infectionTick(uint32_t diff) {
        for(auto it=infected.begin();it!=infected.end();) {
            auto* p=playerUnit(it->first);
            auto& in=it->second;
            if(!p||p->dead){it=infected.erase(it);continue;}
            in.leftMs=in.leftMs>diff?in.leftMs-diff:0;
            if(in.tickMs>diff)in.tickMs-=diff;
            else {in.tickMs+=1000-diff;icc::carriedDamage(*this,*p,69674,40,3413,3587);}
            if(!in.leftMs) { // AfterEffectRemove: the Little Ooze
                const uint64_t who=p->guid;
                if(auto* s=summon(icc2::kLittleOoze,p->x,p->y,p->z,p->orientation,kLocalSummonTimedOrDead,300000)) {
                    setDataOn(*s,1,icc2::lo32(who));setDataOn(*s,2,icc2::hi32(who));
                }
                it=infected.erase(it);continue;
            }
            ++it;
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        infectionTick(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evSlimeSpray: {
                    const uint64_t v=victim();
                    auto t=icc2::randomPlayers(*this,1,[&](const LocalRealmPlayer& p){return p.guid!=v;});
                    if(!t.empty()) {
                        sprayFacing=angleTo(t[0]->guid);setFacing(sprayFacing);
                        talk(kEmoteSlimeSpray);
                        holdChase(true);stopMoving();sprayTicks=5;events.schedule(evSprayTick,1000);
                    }
                    events.repeat(20000);
                    break;
                }
                case evSprayTick:
                    if(sprayTicks==5)talk(kSaySlimeSpray);
                    for(auto* p:icc::instancePlayers(*this)) {
                        const float d2=distance2(p->x,p->y,0.f,me().x,me().y,0.f);
                        if(d2>400.f)continue;
                        float a=std::atan2(p->y-me().y,p->x-me().x)-sprayFacing;
                        while(a>float(M_PI))a-=2.f*float(M_PI);
                        while(a<-float(M_PI))a+=2.f*float(M_PI);
                        if(std::fabs(a)<=float(M_PI)/6.f) {
                            icc::carriedDamage(*this,*p,69507,40,5363,5637);
                            // spell_rotface_* Slime Spray damage: Green Blight Residue to a character with Residue Rendezvous
                            if(localQuestIncomplete(*p,24873)||localQuestIncomplete(*p,24878))g.iccGiveResidue(p->guid,1);
                        }
                    }
                    if(--sprayTicks)events.repeat(1000);else holdChase(false);
                    break;
                case evHastenInfections:
                    if(infectionCooldown>=8000){infectionCooldown-=2000;events.repeat(90000);}
                    break;
                case evMutatedInfection: {
                    const uint64_t v=victim();
                    auto t=icc2::randomPlayers(*this,1,[&](const LocalRealmPlayer& p){return p.guid!=v&&!infected.count(p.guid);});
                    if(!t.empty()){infected[t[0]->guid]={12000,1000};talk(kEmoteMutatedInfection,t[0]->guid);}
                    events.repeat(infectionCooldown);
                    break;
                }
                case evOozeFlood:
                    if(auto* p=putricide())doActionOf(*p,-3667806); // SAY_ROTFACE_OOZE_FLOOD
                    events.repeat(25000);
                    break;
                case evVileGas: { // 4.1899 minTargets RAID_MODE<uint32>(3, 8, 3, 8)
                    auto far=icc2::randomPlayers(*this,64,[&](const LocalRealmPlayer& p){return distance2(p.x,p.y,p.z,me().x,me().y,me().z)>=25.f;});
                    auto pick=far.size()>=raidMode<uint32_t>(3,8,3,8)?far:icc2::randomPlayers(*this,1,[](const LocalRealmPlayer&){return true;});
                    if(!pick.empty()&&putricide()){vileX=pick[0]->x;vileY=pick[0]->y;vileZ=pick[0]->z;vileTicks=3;events.schedule(evVileTick,2000);}
                    events.repeat(urand(15000,20000));
                    break;
                }
                case evVileTick:
                    if(vileTicks) {
                        if(spawnMode()==3)icc2::damageAround(*this,vileX,vileY,vileZ,8.f,73020,40,6180,6496);
                        else icc2::damageAround(*this,vileX,vileY,vileZ,8.f,73019,40,4753,4997);
                        if(--vileTicks)events.repeat(2000);
                    }
                    break;
                default:break;
            }
            if(casting())return;
        }
        if(sprayTicks)return;
        doMeleeAttackIfReady();
    }
};

/// 4.1584 Sticky Ooze 69774 (a trigger missile of the persistent 69776) carried for both oozes: a patch at the victim's
/// spot; every second the characters within 6 yd take 69778's 2925-3075 nature/shadow. Deviation: the patch lasts 20 s
/// (69776 has no duration of its own in the client file) and does not slow.
static void localStickyOoze(LocalCreatureAI& ai,std::vector<LocalIccPatch>& patches) {
    if(auto* v=ai.playerUnit(ai.victim()))patches.push_back({v->x,v->y,v->z,6.f,20000,1000,1000,69778,40,2925,3075});
}

// port 36897 npc_little_ooze Northrend/IcecrownCitadel/boss_rotface.cpp
/// 4.1584 npc_little_ooze (ScriptedAI): at its first update Weak Radiating Ooze 69750 on itself, Sticky Ooze at 5 s
/// (15 s), threat reset, zone combat, and 500000 threat on the character it came from (Rotface's port passes it,
/// IsSummonedBy's summoner). Little Ooze Combine 69537 (spell_rotface_little_ooze_combine): a second Little Ooze within
/// 3 yd - both go and a Big Ooze 36899 appears (69889's summon); a Big Ooze within 3 yd takes it in (its port, Large Ooze
/// Buff Combine). Its evade is zone combat again. It despawns at death.
/// Deviations: the combine auras are a 3 yd distance check made by the port; Sticky Ooze as localStickyOoze.
struct PortLittleOoze : LocalCreatureAI {
    enum : uint32_t { evStickyOoze=1 };
    uint32_t targetLo=0,targetHi=0;
    bool first=true,merged=false;
    std::vector<LocalIccPatch> patches;
    using LocalCreatureAI::LocalCreatureAI;
    void setData(uint32_t type,uint32_t data) override {if(type==1)targetLo=data;else if(type==2)targetHi=data;}
    void enterEvadeMode() override {setInCombatWithZone();}
    void justDied(uint64_t) override {despawnOrUnsummon(me());}
    void updateAI(uint32_t diff) override {
        localIccPatchesUpdate(*this,patches,diff);
        if(merged)return;
        if(first) {
            first=false;
            doCastSelf(69750,true);
            events.reset();events.schedule(evStickyOoze,5000);
            resetAllThreat();setInCombatWithZone();
            const uint64_t t=(uint64_t(targetHi)<<32)|targetLo;
            if(playerUnit(t)){addThreat(t,500000);attackStart(me(),t);}
        }
        auto& m=me();
        for(auto* o:creaturesWithEntryInRange(icc2::kLittleOoze,3.f)) {
            if(o->guid==guid||!icc::alive(o)||o->guid<guid)continue;
            merged=true;
            summon(icc2::kBigOoze,(m.x+o->x)/2.f,(m.y+o->y)/2.f,m.z,m.orientation,kLocalSummonTimedOrDead,600000);
            despawnOrUnsummon(*o);despawnOrUnsummon(m);
            return;
        }
        if(!updateVictim())return;
        events.update(diff);
        if(events.execute()==evStickyOoze){localStickyOoze(*this,patches);events.repeat(15000);}
        doMeleeAttackIfReady();
    }
};

// port 36899 npc_big_ooze Northrend/IcecrownCitadel/boss_rotface.cpp
/// 4.1584 npc_big_ooze (ScriptedAI): at its first update Radiating Ooze 69760 on itself and one stack of Unstable Ooze,
/// Sticky Ooze at 5 s (15 s), zone combat, the nearest character within 100 yd attacked. Large Ooze Combine 69552 and Large
/// Ooze Buff Combine 69611: another Big Ooze within 3 yd - their stacks summed (at most 5), the other gone; a Little Ooze
/// within 3 yd - one stack more, the little one gone. At five stacks Sticky Ooze stops, Rotface's line, and Unstable Ooze
/// Explosion. Its evade is zone combat again.
/// Deviations:
///  * Unstable Ooze 69558's stacks are the port's count; the 20 % damage per stack is not applied.
///  * Unstable Ooze Explosion 69839 (spell_rotface_unstable_ooze_explosion_init / _explosion) is carried: every character
///    within 100 yd marks a spot; 2 s later (the missile) every character within 6 yd of a spot takes 69833's 9750-10250
///    nature/shadow. The ooze is hidden at once and despawns (the suicide aura's DespawnOrUnsummon), 3 s later here.
///  * The EMOTE_UNSTABLE_EXPLOSION of the ooze itself is not said (no creature_text rows for 36899).
struct PortBigOoze : LocalCreatureAI {
    enum : uint32_t { evStickyOoze=1, evExplode=2, evGone=3 };
    uint8_t stacks=1;
    bool first=true,exploded=false;
    std::vector<std::array<float,3>> spots;
    std::vector<LocalIccPatch> patches;
    using LocalCreatureAI::LocalCreatureAI;
    void enterEvadeMode() override {setInCombatWithZone();}
    void justDied(uint64_t) override {despawnOrUnsummon(me());}
    void setData(uint32_t type,uint32_t data) override {if(type==1)stacks=uint8_t(std::min<uint32_t>(5,data));}
    uint32_t getData(uint32_t type) override {return type==1?stacks:0;}
    void addStacks(uint8_t n) {
        if(exploded)return;
        stacks=uint8_t(std::min(5,stacks+n));
        if(stacks<5)return;
        exploded=true;
        events.cancel(evStickyOoze);
        if(auto* r=icc2::first(*this,icc2::kRotface))doActionOf(*r,PortRotface::kActionUnstableExplosion);
        setInstanceCriteria(12984,12966,false);setInstanceCriteria(12985,12983,false); // 4.1895 the explosion: DATA_OOZE_DANCE_ACHIEVEMENT false
        spots.clear();
        for(auto* p:icc::instancePlayers(*this))if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=10000.f)spots.push_back({p->x,p->y,p->z});
        setVisible(false);setReactState(0);stopMoving();
        events.schedule(evExplode,2000);
    }
    void updateAI(uint32_t diff) override {
        localIccPatchesUpdate(*this,patches,diff);
        events.update(diff);
        if(exploded) {
            switch(events.execute()) {
                case evExplode:
                    for(const auto& s:spots)icc2::damageAround(*this,s[0],s[1],s[2],6.f,69833,40,9750,10250);
                    events.schedule(evGone,1000);
                    break;
                case evGone:despawnOrUnsummon(me());break;
                default:break;
            }
            return;
        }
        if(first) {
            first=false;
            doCastSelf(69760,true);
            events.schedule(evStickyOoze,5000);
            resetAllThreat();setInCombatWithZone();
            if(const uint64_t p=selectNearbyPlayer(100.f))attackStart(me(),p);
        }
        for(auto* o:creaturesWithEntryInRange(icc2::kLittleOoze,3.f))if(icc::alive(o)){despawnOrUnsummon(*o);addStacks(1);if(exploded)return;}
        for(auto* o:creaturesWithEntryInRange(icc2::kBigOoze,3.f)) {
            if(o->guid==guid||!icc::alive(o)||o->guid<guid||o->npcHidden)continue;
            uint8_t other=1;
            if(auto* ai=g.creatureAI(*o))other=uint8_t(std::max<uint32_t>(1,ai->getData(1)));
            despawnOrUnsummon(*o);addStacks(other);
            if(exploded)return;
        }
        if(!updateVictim())return;
        if(events.execute()==evStickyOoze){localStickyOoze(*this,patches);events.repeat(15000);}
        doMeleeAttackIfReady();
    }
};

// port 37217 npc_precious_icc Northrend/IcecrownCitadel/boss_rotface.cpp
/// 4.1584 npc_precious_icc (ScriptedAI): Decimate at 20-25 s (20-25 s), Mortal Wound 71127 on its victim every 1.5-2.5 s,
/// Awaken Plagued Zombies at 25-30 s (its emote); its zombies attack a random target and go when it resets or dies. Its
/// death: Rotface's line when he lives.
/// Deviations: Decimate 71123 as Stinky's (see PortStinkyIcc). Awaken Plagued Zombies 71159 (refused summon) is the port
/// summoning one Plagued Zombie 38104 within 20 yd (the spell's one summon) for its 3 s cast.
struct PortPreciousIcc : LocalCreatureAI {
    enum : uint8_t { kEmotePreciousZombies=0 };
    enum : uint32_t { evDecimate=1, evMortalWound=2, evSummonZombies=3, evZombiesCast=4 };
    std::vector<uint64_t> zombies;
    using LocalCreatureAI::LocalCreatureAI;
    void despawnZombies(){for(const auto z:zombies)if(auto* m=g.npc(z))despawnOrUnsummon(*m);zombies.clear();}
    void reset() override {events.reset();despawnZombies();}
    void justEngagedWith(uint64_t) override {
        events.schedule(evDecimate,urand(20000,25000));events.schedule(evMortalWound,urand(1500,2500));
        events.schedule(evSummonZombies,urand(25000,30000));
    }
    void justDied(uint64_t) override {
        despawnZombies();
        if(auto* r=icc2::first(*this,icc2::kRotface))doActionOf(*r,PortRotface::kActionPreciousDied);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evDecimate:
                    for(auto* p:icc::instancePlayers(*this)) {
                        if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)>900.f)continue;
                        const uint32_t floor=uint32_t(uint64_t(p->maxHealth)*15u/100u);
                        if(p->health>floor)g.soloUnscaledHit([&]{icc::carriedDamage(*this,*p,71123,1,p->health-floor);}); /* Solo-Balance: a share of health or an already scaled amount, never scaled again */
                    }
                    events.repeat(urand(20000,25000));
                    break;
                case evMortalWound:doCastVictim(71127);events.repeat(urand(1500,2500));break;
                case evSummonZombies:
                    talk(kEmotePreciousZombies);holdChase(true);events.schedule(evZombiesCast,3000);
                    events.repeat(urand(20000,30000));
                    break;
                case evZombiesCast: {
                    holdChase(false);
                    const float a=float(urand(0,628))/100.f,d=float(urand(5,20));
                    if(auto* z=summon(icc2::kPlaguedZombie,me().x+d*std::cos(a),me().y+d*std::sin(a),me().z,a,kLocalSummonTimedOrDead,300000)) {
                        zombies.push_back(z->guid);
                        if(const uint64_t t=selectTarget(Select::Random))attackStart(*z,t);
                    }
                    break;
                }
                default:break;
            }
        }
        if(events.has(evZombiesCast))return;
        doMeleeAttackIfReady();
    }
};

// ================================================================ Professor Putricide

// port 36678 boss_professor_putricide Northrend/IcecrownCitadel/boss_professor_putricide.cpp
/// 4.1584 boss_professor_putricide (BossAI).
///  * Outside his fight: ACTION_FESTERGUT_COMBAT / ACTION_ROTFACE_COMBAT run him to his watch point over the boss's
///    chamber; arriving while that boss is in combat it is set IN_PROGRESS, he faces it, and at Festergut's he speaks the
///    Gaseous Blight line and releases the gas (Festergut's blight starts) - else he evades. ACTION_FESTERGUT_GAS: the gas
///    line again. ACTION_FESTERGUT_DEATH / ACTION_ROTFACE_DEATH: his line 4 s / 4.5 s later, then he evades (back to his
///    table). He is not selectable until Festergut and Rotface are both done.
///  * The pull needs the Plagueworks' requirements and him within 10 yd of home (else he evades). The aggro line, zone
///    combat, IN_PROGRESS. Berserk 47008 with the line at 10 min. Phase 1: Slime Puddle at 10 s (35 s) on two random
///    characters, Unstable Experiment at 30-35 s (35-40 s, its emote). At 80 % (then 35 %) health he turns passive and
///    changes phase: the abilities are delayed 24 s, Tear Gas, 2.5 s later the run to his table; there Create Concoction
///    (phase 2) or Guzzle Potions (phase 3), 2.25 s after the cast SAY_TRANSFORM_1 / _2, and 5.5 s / 8.5 s later he
///    attacks again. Phase 2 adds Malleable Goo at 25-28 s (25-30 s, its emote) and Choking Gas Bomb at 35-40 s (35-40 s,
///    its emote); phase 3 ends Unstable Experiment and adds Mutated Plague on his victim every 10 s. He only fights
///    characters in his laboratory (CanAIAttack: z 388-410, y above 3157.1, within 80 yd of the room's centre). Slay and
///    death lines.
/// Deviations:
///  * His lines for Festergut and Rotface are spoken by his own port when those bosses call him (DoAction), as the
///    generator does not count a vehicle template as their talker. Release Gas Visual 69125 is not cast.
///  * Slime Puddle 70341 (a trigger missile of the Growing Ooze Puddle summon 70342) is carried: a Growing Ooze Puddle
///    37690 is summoned at each target; the port keeps each puddle's grow stacks (seven at the summon, one more every
///    1.5 s - Grow Stacker 70345) and every second every character within 1.5 yd + 0.3 yd per stack (at most 20 stacks)
///    takes Slime Puddle 70346's 4388-4612 nature/shadow, each character in it taking one stack away (the puddle shrinking
///    as it is soaked). The radius per stack is the port's estimate.
///  * Unstable Experiment 70351 (spell_putricide_unstable_experiment) is carried: after its 2.5 s cast the stage flips and
///    5 s later (71412 / 71415's periodic summon 71413 / 71414) a Volatile Ooze 37697 (stage 0, the Mad Scientist Stalker
///    east of x 4350) or a Gas Cloud 37562 (stage 1, the one west of it) appears at that stalker.
///  * Tear Gas 71617 (its stun 71615) is not carried: the characters are not stunned. Create Concoction 71621 and Guzzle
///    Potions 71893 are 4 s of standing still at the table (their cast time).
///  * 4.1900 the Mutated Abomination: the Drink Me! table (201584) - its Mutated Transformation 70308 (spell_putricide_mutation_init:
///    refused in phase 3, with him dead or an abomination of his alive) and 5 s later 70311 / 71503 (GetSpawnMode() & 1): the
///    Mutated Abomination 37672 / 38285 summoned at the character, who rides it (VEHICLE_SPELL_RIDE_HARDCODED), its energy 0 of
///    100 with no regeneration (Abomination Vehicle Power Drain 70385), him in zone combat (putricideDrinkMe, PortMutatedAbomination).
///    His abominations count as his summons (GetData(DATA_ABOMINATION)).
///  * 4.1900 Unholy Infusion (24749 / 24757's Shadowmourne step): a character wearing Shadow's Edge who damages him puts
///    Shadow's Fate on him (gone at his reset); at his death in 25 player with it, Unholy Infusion Credit 71518 (QUEST_COMPLETE
///    24749, ReqTargetAura Shadow Infusion 71516) completes the quest of the instance's characters holding Shadow Infusion (the
///    abomination's bar gives it).
///  * Malleable Goo 70852 is carried: 2 s later (the missile) 70853's 14625-15375 nature/shadow at the characters within
///    5 yd of where the target stood; no attack-speed slow.
///  * Choking Gas Bomb 71255 is carried: three Choking Gas Bombs 38159 within 5-10 yd of him; every second the characters
///    within 3 yd of a bomb take Choking Gas 71278's 5363-5637 shadow, and after 20 s each explodes for Choking Gas
///    Explosion 71279's 15600-16400 shadow within 10 yd and is gone.
///  * Mutated Plague 72451 (spell_putricide_mutated_plague_aura) is carried: a stack on his victim (3 min); every 3 s every
///    character in the instance takes 72454's 75 shadow times 2.5 to the power of the stacks; no heal on removal.
///  * 4.1899 heroic. Unbound Plague (IsHeroic: EVENT_UNBOUND_PLAGUE at 20 s, 90 s, 3.5 s retry) at a random character other
///    than his victim within 45 yd, carried: 60 s; every second its carrier takes 72855 / 72856's 200 / 800 shadow times 1.25
///    to the power of the tick (spell_putricide_unbound_plague_dmg_aura); its search (70917, 0.5 s, from the second tick on,
///    spell_putricide_unbound_plague) passes it with the time left to one random other living character within 3 yd, the
///    old carrier then shielded 5 s (Unbound Plague Bounce Protection 70955); Plague Sickness 70953 is not carried. The
///    heroic phase change (ChangePhase: IsHeroic): the abilities are delayed 24 + 25 s, no Tear Gas; SAY_PHASE_TRANSITION_HEROIC,
///    two Unstable Experiments at once (a Volatile Ooze and a Gas Cloud 5 s later) and the run straight to his table, where
///    he drinks 25 s later (POINT_TABLE_COMBAT: IsHeroic() ? 25s : 0ms). The 25-player Gas / Ooze Variable split and the
///    25-player Unholy Infusion credit are not carried.
struct PortProfessorPutricide : LocalBossAI {
    enum : uint8_t { kSayFestergutGaseousBlight=0, kSayFestergutDeath=1, kSayRotfaceOozeFlood=2, kSayRotfaceDeath=3, kSayAggro=4,
                     kEmoteUnstableExperiment=5, kSayPhaseTransitionHeroic=6, kSayTransform1=7, kSayTransform2=8, kEmoteMalleableGoo=9, kEmoteChokingGasBomb=10,
                     kSayKill=11, kSayBerserk=12, kSayDeath=13 };
    enum : uint32_t { evBerserk=1, evSlimePuddle=2, evUnstableExperiment=3, evGoToTable=4, evTableDrinkStuff=5, evPhaseTransition=6,
                      evResumeAttack=7, evMalleableGoo=9, evChokingGasBomb=10, evMutatedPlague=11, evExperimentDone=12,
                      evExperimentSummon=13, evGooLand=14, evDrinkDone=15, evUnboundPlague=16 };
    static constexpr uint8_t kGroupAbilities=1;
    static constexpr int32_t kActionFestergutCombat=-3667801,kActionFestergutDeath=-3667802,kActionFestergutGas=-3667803,
                             kActionRotfaceCombat=-3667804,kActionRotfaceDeath=-3667805,kActionRotfaceFlood=-3667806;
    static constexpr uint32_t kPointFestergut=366260,kPointRotface=366270,kPointTable=366780,kPointTableCombat=366781;
    static constexpr float kFestergutWatch[4]={4324.820f,3166.03f,389.3831f,3.316126f};
    static constexpr float kRotfaceWatch[4]={4390.371f,3164.50f,389.3890f,5.497787f};
    static constexpr float kTable[4]={4356.190f,3262.90f,389.4820f,1.483530f};
    struct Puddle { uint64_t guid; uint32_t stacks,growMs,tickMs; };
    struct Bomb { uint64_t guid; uint32_t leftMs,tickMs; };
    std::vector<Puddle> puddles;
    std::vector<Bomb> bombs;
    std::vector<std::array<float,3>> gooSpots;
    uint32_t sayFestergutDeathMs=0,sayRotfaceDeathMs=0,plagueTickMs=3000,plagueLeftMs=0;
    uint8_t experimentState=0,phase=1,plagueStacks=0,summonStage=0;
    struct Unbound { uint64_t carrier; uint32_t leftMs,tickMs,ticks,searchMs,searchTicks; };
    std::vector<Unbound> unbound; // 4.1899 heroic Unbound Plague (one at a time)
    std::vector<std::pair<uint64_t,uint32_t>> bounceShield; // Unbound Plague Bounce Protection 70955
    bool callEvade=false,changePhase=false,enteredCombat=false;
    bool shadowsFate=false; // 4.1900
    std::unordered_map<uint64_t,double> shadowInfusion; // 4.1900 Shadow Infusion 71516 (expiry, g.now)
    static constexpr uint32_t kAbomination10=37672,kAbomination25=38285;
    using LocalBossAI::LocalBossAI;
    /// GetData(DATA_ABOMINATION): one of his summons is a living Mutated Abomination.
    bool abominationAlive() {
        for(const auto id:summons)if(const auto* s=creatureUnit(id);icc::alive(s)&&(s->entry==kAbomination10||s->entry==kAbomination25))return true;
        return false;
    }
    /// spell_putricide_eat_ooze: the nearest Growing Ooze Puddle within 15 yd of the hull - four grow stacks off, or it goes.
    bool eatPuddle(const LocalRealmNpc& hull) {
        Puddle* best=nullptr;float bestD=15.f*15.f;
        for(auto& p:puddles)if(const auto* m=creatureUnit(p.guid);icc::alive(m)) {
            const float d=distance2(m->x,m->y,m->z,hull.x,hull.y,hull.z);if(d<=bestD){bestD=d;best=&p;}
        }
        if(!best)return false;
        if(best->stacks<=4){if(auto* m=creatureUnit(best->guid))despawnOrUnsummon(*m);best->guid=0;}
        else best->stacks-=4;
        return true;
    }
    static bool wearsShadowsEdge(const LocalRealmPlayer& p){return std::find(p.equipment.begin(),p.equipment.end(),49888u)!=p.equipment.end();}
    void reset() override {
        LocalBossAI::reset();
        if(engaged()||me().dead)return;
        sayFestergutDeathMs=sayRotfaceDeathMs=0;experimentState=0;phase=1;changePhase=false;
        puddles.clear();bombs.clear();gooSpots.clear();plagueStacks=0;plagueLeftMs=0;unbound.clear();bounceShield.clear();
        shadowsFate=false; // the evade's RemoveAllAuras
        setReactState(2);
        setUnitFlag(kLocalUnitFlagNotSelectable,!(bossState(icc2::kBossRotface)==kLocalBossDone&&bossState(icc2::kBossFestergut)==kLocalBossDone));
    }
    uint32_t getData(uint32_t type) override {return type==1?experimentState:type==2?phase:0;}
    void setData(uint32_t type,uint32_t data) override {if(type==1)experimentState=data?1:0;}
    static bool inLab(const LocalRealmPlayer& p) {
        return p.z>388.f&&p.z<410.f&&p.y>3157.1f&&distance2(p.x,p.y,0.f,4356.f,3211.f,0.f)<80.f*80.f;
    }
    void justEngagedWith(uint64_t) override {
        auto& m=me();
        if(!icc2::lowerSpireDone(*this)||bossState(icc2::kBossFestergut)!=kLocalBossDone||bossState(icc2::kBossRotface)!=kLocalBossDone||
           distance2(m.x,m.y,0.f,m.homeX,m.homeY,0.f)>100.f){enterEvadeModeOf(m);return;}
        enteredCombat=true;
        events.reset();
        events.schedule(evBerserk,600000);
        events.schedule(evSlimePuddle,10000,kGroupAbilities);
        events.schedule(evUnstableExperiment,urand(30000,35000),kGroupAbilities);
        if(isHeroic())events.schedule(evUnboundPlague,20000,kGroupAbilities); // 4.1899 IsHeroic(): EVENT_UNBOUND_PLAGUE
        talk(kSayAggro);_justEngagedWith();
        // DATA_NAUSEA_ACHIEVEMENT true (Nausea, Heartburn, Indigestion...). Only Regurgitated Ooze clears it, cast from the
        // Mutated Abomination (4.1900 PortMutatedAbomination).
        setInstanceCriteria(12987,12968,true);setInstanceCriteria(12988,12981,true);
    }
    void justReachedHome() override {
        if(enteredCombat){enteredCombat=false;setBossState(icc2::kBossPutricide,kLocalBossFail);}
        unbound.clear();bounceShield.clear();
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSayKill);}
    void justDied(uint64_t) override {
        _justDied();talk(kSayDeath);puddles.clear();bombs.clear();plagueStacks=0;unbound.clear();
        if(is25ManRaid()&&shadowsFate) // DoCastAOE(SPELL_UNHOLY_INFUSION_CREDIT): ReqTargetAura Shadow Infusion
            for(auto* p:icc::instancePlayers(*this)) {
                const auto it=shadowInfusion.find(p->guid);
                if(it!=shadowInfusion.end()&&it->second>g.now&&localQuestIncomplete(*p,24749))
                    g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|24749u,0,1});
            }
    }
    void justSummoned(LocalRealmNpc& s) override {
        if(s.entry==kAbomination10||s.entry==kAbomination25){summons.push_back(s.guid);return;} // JustSummoned: listed, no zone combat
        if(!engaged()){despawnOrUnsummon(s);return;}
        summons.push_back(s.guid);
        if(s.entry==icc2::kVolatileOoze||s.entry==icc2::kGasCloud)doZoneInCombat(&s);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(const auto* a=playerUnit(attacker);a&&damage&&wearsShadowsEdge(*a))shadowsFate=true; // 4.1900 Unsated Craving's Shadow's Fate
        LocalBossAI::damageTaken(attacker,damage);
        if(changePhase)return;
        const auto& m=me();
        const uint64_t after=m.health>damage?m.health-damage:0;
        if((phase==1&&after*100<=uint64_t(m.maxHealth)*80u)||(phase==2&&after*100<=uint64_t(m.maxHealth)*35u)){setReactState(0);changePhase=true;}
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        switch(id) {
            case kPointFestergut:
                if(auto* f=icc2::first(*this,icc2::kFestergut);f&&creatureEngaged(*f)) {
                    setBossState(icc2::kBossFestergut,kLocalBossInProgress);
                    setFacing(kFestergutWatch[3]);
                    talk(kSayFestergutGaseousBlight);
                    doActionOf(*f,-3662602); // PortFestergut::kActionBlightStart
                } else callEvade=true;
                break;
            case kPointRotface:
                if(auto* r=icc2::first(*this,icc2::kRotface);r&&creatureEngaged(*r)) {
                    setBossState(icc2::kBossRotface,kLocalBossInProgress);setFacing(kRotfaceWatch[3]);
                } else callEvade=true;
                break;
            case kPointTable:setFacing(kTable[3]);break;
            case kPointTableCombat:setFacing(kTable[3]);stopMoving();events.schedule(evTableDrinkStuff,isHeroic()?25000:0);break; // 4.1899 IsHeroic() ? 25s : 0ms
            default:break;
        }
    }
    void doAction(int32_t action) override {
        switch(action) {
            case kActionFestergutCombat:me().npcWalking=false;movePoint(kPointFestergut,kFestergutWatch[0],kFestergutWatch[1],kFestergutWatch[2]);break;
            case kActionFestergutDeath:sayFestergutDeathMs=4000;break;
            case kActionFestergutGas:talk(kSayFestergutGaseousBlight);break;
            case kActionRotfaceCombat:me().npcWalking=false;movePoint(kPointRotface,kRotfaceWatch[0],kRotfaceWatch[1],kRotfaceWatch[2]);break;
            case kActionRotfaceDeath:sayRotfaceDeathMs=4500;break;
            case kActionRotfaceFlood:talk(kSayRotfaceOozeFlood);break;
            default:break;
        }
    }
    /// EnterEvadeMode out of combat away from home: the run back to the table.
    void evadeToTable() {
        enterEvadeModeOf(me());
        movePoint(kPointTable,kTable[0],kTable[1],kTable[2]);
    }
    void experimentSummon(uint8_t stage) {
        for(auto* st:creaturesWithEntryInRange(icc2::kMadScientistStalker,200.f)) {
            if(!((st->x>4350.f&&stage==0)||(st->x<4350.f&&stage==1)))continue;
            summon(stage==0?icc2::kVolatileOoze:icc2::kGasCloud,st->x,st->y,st->z,st->orientation,kLocalSummonTimedOrDead,600000);
            break;
        }
    }
    void changePhaseNow() {
        const uint32_t heroicDelay=isHeroic()?25000:0; // 4.1899 IsHeroic() ? 25s : 0ms
        events.delayEvents(24000+heroicDelay,kGroupAbilities);
        holdChase(true);stopMoving();
        if(!isHeroic())events.schedule(evGoToTable,2500); // Tear Gas, then the table
        else {
            talk(kSayPhaseTransitionHeroic);
            // two triggered Unstable Experiments: each flips the stage and summons its ooze 5 s later
            const uint8_t first=experimentState;
            scheduler.schedule(5000,[this,first](LocalTaskContext&){experimentSummon(first);experimentSummon(first?0:1);});
            me().npcWalking=false;movePoint(kPointTableCombat,kTable[0],kTable[1],kTable[2]);
        }
        if(phase==1) {
            phase=2;
            events.schedule(evMalleableGoo,urand(25000,28000),kGroupAbilities);
            events.schedule(evChokingGasBomb,urand(35000,40000),kGroupAbilities);
        } else if(phase==2) {
            phase=3;
            events.cancel(evUnstableExperiment);events.cancel(evExperimentDone);events.cancel(evExperimentSummon);
            events.schedule(evMutatedPlague,10000,kGroupAbilities);
        }
    }
    void unboundTick(uint32_t diff) {
        for(auto& b:bounceShield)b.second=b.second>diff?b.second-diff:0;
        std::erase_if(bounceShield,[](const auto& b){return !b.second;});
        if(unbound.empty())return;
        auto& u=unbound.front();
        auto* c=playerUnit(u.carrier);
        if(!c||c->dead||u.leftMs<=diff){unbound.clear();return;}
        u.leftMs-=diff;
        if(u.tickMs>diff)u.tickMs-=diff;
        else {
            u.tickMs=1000;++u.ticks;
            const double base=double(raidMode<uint32_t>(200,200,200,800));
            icc::carriedDamage(*this,*c,spawnMode()==3?72856:72855,32,uint32_t(std::min(base*std::pow(1.25,double(u.ticks)),2000000.0)));
        }
        if(u.searchMs>diff){u.searchMs-=diff;return;}
        u.searchMs=500;
        if(++u.searchTicks<2)return; // FilterTargets: GetTickNumber() < 2 - nothing
        std::vector<LocalRealmPlayer*> near;
        for(auto* p:icc::instancePlayers(*this)) {
            if(p->guid==c->guid||p->dead||distance2(p->x,p->y,p->z,c->x,c->y,c->z)>9.f)continue;
            if(std::any_of(bounceShield.begin(),bounceShield.end(),[&](const auto& b){return b.first==p->guid;}))continue;
            near.push_back(p);
        }
        if(near.empty())return;
        auto* to=near[urand(0,uint32_t(near.size()-1))];
        bounceShield.push_back({c->guid,5000});
        u.carrier=to->guid;u.tickMs=1000;u.ticks=0;u.searchMs=500;u.searchTicks=0; // a new aura: its ticks count anew
    }
    void carried(uint32_t diff) {
        unboundTick(diff);
        for(auto& p:puddles) {
            auto* m=g.npc(p.guid);
            if(!icc::alive(m)){p.guid=0;continue;}
            if(p.growMs>diff)p.growMs-=diff;else{p.growMs+=1500-diff;p.stacks=std::min<uint32_t>(p.stacks+1,20);}
            if(p.tickMs>diff){p.tickMs-=diff;continue;}
            p.tickMs=1000;
            const float r=1.5f+0.3f*float(p.stacks);
            for(auto* pl:icc::instancePlayers(*this)) {
                if(distance2(pl->x,pl->y,0.f,m->x,m->y,0.f)>r*r||std::fabs(pl->z-m->z)>5.f)continue;
                icc::carriedDamage(*this,*pl,70346,40,4388,4612);
                if(p.stacks)--p.stacks;
            }
        }
        std::erase_if(puddles,[](const Puddle& p){return !p.guid;});
        for(auto& b:bombs) {
            auto* m=g.npc(b.guid);
            if(!icc::alive(m)){b.guid=0;continue;}
            b.leftMs=b.leftMs>diff?b.leftMs-diff:0;
            if(!b.leftMs){icc2::damageAround(*this,m->x,m->y,m->z,10.f,71279,32,15600,16400);despawnOrUnsummon(*m);b.guid=0;continue;}
            if(b.tickMs>diff){b.tickMs-=diff;continue;}
            b.tickMs=1000;
            icc2::damageAround(*this,m->x,m->y,m->z,3.f,71278,32,5363,5637);
        }
        std::erase_if(bombs,[](const Bomb& b){return !b.guid;});
        if(plagueStacks) {
            plagueLeftMs=plagueLeftMs>diff?plagueLeftMs-diff:0;
            if(!plagueLeftMs)plagueStacks=0;
            else if(plagueTickMs>diff)plagueTickMs-=diff;
            else {
                plagueTickMs+=3000-diff;
                const uint32_t dmg=uint32_t(std::min(75.0*std::pow(2.5,double(plagueStacks)),2000000.0));
                for(auto* p:icc::instancePlayers(*this))icc::carriedDamage(*this,*p,72454,32,dmg);
            }
        }
    }
    bool standingStill() {
        return events.has(evTableDrinkStuff)||events.has(evGoToTable)||events.has(evDrinkDone)||events.has(evPhaseTransition)||events.has(evResumeAttack)||events.has(evExperimentDone);
    }
    void updateAI(uint32_t diff) override {
        auto tick=[&](uint32_t& ms){if(ms>diff){ms-=diff;return false;}ms=0;return true;};
        if(sayFestergutDeathMs){if(tick(sayFestergutDeathMs)){talk(kSayFestergutDeath);evadeToTable();}}
        else if(sayRotfaceDeathMs){if(tick(sayRotfaceDeathMs)){talk(kSayRotfaceDeath);evadeToTable();}}
        else if(callEvade){callEvade=false;evadeToTable();return;}
        if(!updateVictim())return;
        if(auto* v=playerUnit(victim());v&&!inLab(*v)) { // CanAIAttack
            reduceThreat(v->guid,threatOf(v->guid));
            if(!updateVictim())return;
        }
        events.update(diff);
        carried(diff);
        scheduler.update(diff);
        if(casting())return;
        if(changePhase){changePhaseNow();changePhase=false;return;}
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evBerserk:talk(kSayBerserk);doCastSelf(icc2::kBerserk2);break;
                case evSlimePuddle:
                    for(auto* p:icc2::randomPlayers(*this,2,[](const LocalRealmPlayer& q){return inLab(q);}))
                        if(auto* s=summon(icc2::kOozePuddle,p->x,p->y,p->z,0.f,kLocalSummonManual,0))puddles.push_back({s->guid,7,1500,1000});
                    events.repeat(35000);
                    break;
                case evUnstableExperiment:
                    talk(kEmoteUnstableExperiment);
                    holdChase(true);stopMoving();events.schedule(evExperimentDone,2500,kGroupAbilities);
                    events.repeat(urand(35000,40000));
                    break;
                case evExperimentDone:
                    holdChase(false);
                    summonStage=experimentState;experimentState=experimentState?0:1;
                    events.schedule(evExperimentSummon,5000,kGroupAbilities);
                    break;
                case evExperimentSummon:experimentSummon(summonStage);break;
                case evUnboundPlague: { // 4.1899 UnboundPlagueTargetSelector: not his victim, within 45 yd
                    const uint64_t v=victim();
                    auto t=icc2::randomPlayers(*this,1,[&](const LocalRealmPlayer& p){
                        return p.guid!=v&&distance2(p.x,p.y,p.z,me().x,me().y,me().z)<45.f*45.f;});
                    if(!t.empty()){unbound.assign(1,Unbound{t[0]->guid,60000,1000,0,500,0});events.repeat(90000);}
                    else events.repeat(3500);
                    break;
                }
                case evGoToTable:
                    me().npcWalking=false;movePoint(kPointTableCombat,kTable[0],kTable[1],kTable[2]);
                    break;
                case evTableDrinkStuff:
                    if(phase==2||phase==3){holdChase(true);events.schedule(evDrinkDone,4000);}
                    break;
                case evDrinkDone:events.schedule(evPhaseTransition,2250);break;
                case evPhaseTransition:
                    talk(phase==2?kSayTransform1:kSayTransform2);
                    events.schedule(evResumeAttack,phase==2?5500:8500);
                    break;
                case evResumeAttack:
                    holdChase(false);setReactState(2);
                    if(const uint64_t v=victim())attackStart(me(),v);
                    break;
                case evMalleableGoo: {
                    const uint64_t v=victim();
                    // Is25ManRaid(): SelectTargetList of (IsHeroic() ? 3 : 2), else one.
                    auto t=icc2::randomPlayers(*this,is25ManRaid()?(isHeroic()?3:2):1,[&](const LocalRealmPlayer& p){return p.guid!=v&&inLab(p);});
                    if(!t.empty()){talk(kEmoteMalleableGoo);for(auto* p:t)gooSpots.push_back({p->x,p->y,p->z});events.schedule(evGooLand,2000);}
                    events.repeat(urand(25000,30000));
                    break;
                }
                case evGooLand:
                    for(const auto& s:gooSpots)icc2::damageAround(*this,s[0],s[1],s[2],5.f,70853,40,14625,15375);
                    gooSpots.clear();
                    break;
                case evChokingGasBomb:
                    talk(kEmoteChokingGasBomb);
                    for(int i=0;i<3;++i) {
                        const float a=float(urand(0,628))/100.f,d=float(urand(5,10));
                        if(auto* s=summon(icc2::kGasBomb,me().x+d*std::cos(a),me().y+d*std::sin(a),me().z,a,kLocalSummonTimed,21000))bombs.push_back({s->guid,20000,1000});
                    }
                    events.repeat(urand(35000,40000));
                    break;
                case evMutatedPlague:
                    if(victim()){plagueStacks=uint8_t(std::min(plagueStacks+1,30));plagueLeftMs=180000;}
                    events.repeat(10000);
                    break;
                default:break;
            }
            if(casting())return;
        }
        if(standingStill())return;
        doMeleeAttackIfReady();
    }
};

/// 4.1584 npc_putricide_oozeAI's shared target rules (npc_volatile_ooze, npc_gas_cloud): passive; a summon while Putricide
/// is out of combat despawns; it picks a new target 1 s after it reaches its target (the hit of its main spell), when its
/// target is gone or leaves the laboratory (outside 80 yd of the centre or z 380-405), and casts its main spell then.
struct PortPutricideOozeBase : LocalCreatureAI {
    uint64_t target=0;
    uint32_t newTargetMs=1000,followMs=0;
    bool started=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);}
    virtual void castMainSpell()=0;
    virtual void reachedTarget(LocalRealmPlayer&)=0;
    void selectNewTarget(){target=0;stopMoving();newTargetMs=1000;}
    static bool validTarget(const LocalRealmPlayer* p) {
        return p&&!p->dead&&p->health&&distance2(p->x,p->y,0.f,4356.f,3211.f,0.f)<=80.f*80.f&&p->z>=380.f&&p->z<=405.f;
    }
    void updateAI(uint32_t diff) override {
        if(!started) {
            started=true;
            auto* pr=icc2::first(*this,icc2::kPutricide);
            if(!pr||!creatureEngaged(*pr)){despawnOrUnsummon(me());return;}
        }
        if(!newTargetMs) {
            auto* p=playerUnit(target);
            if(!validTarget(p)){selectNewTarget();return;}
            if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=9.f){reachedTarget(*p);selectNewTarget();return;}
            if(followMs>diff)followMs-=diff;else{followMs=500;movePoint(1,p->x,p->y,p->z);}
            return;
        }
        if(newTargetMs>diff){newTargetMs-=diff;return;}
        newTargetMs=0;
        castMainSpell();
    }
    /// The chosen character followed (the main spells' attack on their target; a point move every 0.5 s - the ooze is
    /// passive and never swings).
    void chase(LocalRealmPlayer& p){target=p.guid;followMs=0;}
};

// port 37697 npc_volatile_ooze Northrend/IcecrownCitadel/boss_professor_putricide.cpp
/// 4.1584 npc_volatile_ooze (npc_putricide_oozeAI, main spell Volatile Ooze Adhesive, hit spell Ooze Eruption).
/// Deviations: Volatile Ooze Adhesive 70447 (spell_putricide_ooze_adhesive) is carried - a random character in the
/// laboratory is chased and takes its 4388-4612 nature/shadow every second until the ooze reaches it (no root); Ooze
/// Eruption 70492 (spell_putricide_ooze_eruption_searcher) is carried - within 3 yd of its target its 68250-71750
/// nature/shadow is split evenly among the characters within 10 yd of the target; no knockback.
struct PortVolatileOoze : PortPutricideOozeBase {
    uint32_t adhesiveMs=1000;
    using PortPutricideOozeBase::PortPutricideOozeBase;
    void castMainSpell() override {
        auto t=icc2::randomPlayers(*this,1,[](const LocalRealmPlayer& p){return validTarget(&p);});
        if(t.empty()){newTargetMs=1000;return;}
        chase(*t[0]);adhesiveMs=1000;
    }
    void reachedTarget(LocalRealmPlayer& t) override {
        std::vector<LocalRealmPlayer*> hit;
        for(auto* p:icc::instancePlayers(*this))if(distance2(p->x,p->y,p->z,t.x,t.y,t.z)<=100.f)hit.push_back(p);
        if(hit.empty())return;
        const uint32_t each=urand(68250,71750)/uint32_t(hit.size());
        for(auto* p:hit)icc::carriedDamage(*this,*p,70492,40,each);
    }
    void updateAI(uint32_t diff) override {
        if(target&&!newTargetMs) {
            if(adhesiveMs>diff)adhesiveMs-=diff;
            else if(auto* p=playerUnit(target)){adhesiveMs+=1000-diff;icc::carriedDamage(*this,*p,70447,40,4388,4612);}
        }
        PortPutricideOozeBase::updateAI(diff);
    }
};

// port 37562 npc_gas_cloud Northrend/IcecrownCitadel/boss_professor_putricide.cpp
/// 4.1584 npc_gas_cloud (npc_putricide_oozeAI, main spell Gaseous Bloat with ten stacks, hit spell Expunged Gas).
/// Deviations: Gaseous Bloat 70672 (spell_putricide_gaseous_bloat_aura) is carried - a random character in the laboratory
/// is chased and every 2 s takes 1219-1281 nature/shadow per stack, losing a stack each tick (it starts at ten); Expunged
/// Gas 70701 on reaching it (3 yd) ends the bloat: its base points are 0 in Spell.dbc and AzerothCore 4e80596 sets no
/// damage for it in any script, so it deals none here either.
struct PortGasCloud : PortPutricideOozeBase {
    uint32_t bloatMs=2000;
    uint8_t stacks=0;
    using PortPutricideOozeBase::PortPutricideOozeBase;
    void castMainSpell() override {
        auto t=icc2::randomPlayers(*this,1,[](const LocalRealmPlayer& p){return validTarget(&p);});
        if(t.empty()){newTargetMs=1000;return;}
        chase(*t[0]);stacks=10;bloatMs=2000;
    }
    void reachedTarget(LocalRealmPlayer&) override {stacks=0;}
    void updateAI(uint32_t diff) override {
        if(target&&stacks) {
            if(bloatMs>diff)bloatMs-=diff;
            else if(auto* p=playerUnit(target)) {
                bloatMs+=2000-diff;
                icc::carriedDamage(*this,*p,70672,40,1219u*stacks,1281u*stacks);
                --stacks;
            }
        }
        PortPutricideOozeBase::updateAI(diff);
    }
};

// ================================================================ Blood Prince Council

/// 4.1584 the three princes' shared ScriptedAI (boss_prince_keleseth_icc, boss_prince_taldaram_icc,
/// boss_prince_valanar_icc). Each lies in feign death, immune and passive, until the Blood-Queen's intro stands it up
/// (ACTION_STAND_UP: attackable, the roar 1 s later; Keleseth and Taldaram at 1 health, Valanar at full health with the
/// Invocation of Blood). A pull needs all three alive and not evading (else the puller evades); it zone-combats the other
/// two. Without the Invocation a prince takes no damage - the damage is added to the attacker's threat instead (DamageTaken).
/// ACTION_CAST_INVOCATION: its line, the Invocation, empowered; ACTION_REMOVE_INVOCATION: no longer empowered. Its spell
/// attack replaces its melee (DoSpellAttackIfReady). A prince's death kills the other two (Unit::Kill); a death while
/// evading (_canDie false) is no real death. An evading prince makes the other two evade (once), at full health without
/// the Invocation.
/// Deviations: the feign-death visual (UNIT_DYNFLAG_DEAD, the World Trigger's Feign Death 71598) and the stand-up roar are
/// not shown; AttackStartCaster's 10 yd distance is not kept (the prince chases into melee and casts its spell attack
/// there); Clear All Status Ailments 70939 and Orb Whisperer are not kept. P20 LAN272 the encounter frames: ENGAGE at a valid
/// pull, DISENGAGE at JustDied (a death while evading too) and JustReachedHome. Invocation of Blood 70952 /
/// 70981 / 70982 and its visuals are the port's empowered flag (no shield of its own).
/// 4.1899 Orb Whisperer (CRITERIA_ORB_WHISPERER 10N 13033 / 25N 12969 / 10H 13034 / 25H 13032): set at the council's pull
/// (Valanar's IN_PROGRESS), cleared by any prince's or flame ball's hit on a character above RAID_MODE(23000, 25000)
/// (DamageDealt -> DATA_ORB_WHISPERER_ACHIEVEMENT 0).
struct icc2orb {
static void set(LocalCreatureAI& ai,bool met){ai.setInstanceCriteria(13033,12969,met);ai.setInstanceCriteria(13034,13032,met);}
static void dealt(LocalCreatureAI& ai,uint64_t victim,uint32_t damage){
    if(ai.playerUnit(victim)&&damage>ai.raidMode<uint32_t>(23000,25000,23000,25000))set(ai,false);
}
};
struct PortBloodPrince : LocalBossAI {
    static constexpr int32_t kActionStandUp=-3797001,kActionCastInvocation=-3797002,kActionRemoveInvocation=-3797003,kActionEvade=-3797004;
    void damageDealt(uint64_t victim,uint32_t& damage) override {icc2orb::dealt(*this,victim,damage);} // 4.1899 DamageDealt
    bool empowered=false,stood=false,evading=false,canDie=true;
    float spellAttackTimer=0.f;
    using LocalBossAI::LocalBossAI;
    virtual uint32_t lance() const {return 0;}
    virtual uint8_t invocationSay() const {return 0;}
    virtual void standUpHealth(){me().health=1;}
    virtual void startEvents()=0;
    void initializeAI() override {
        reset();
        if(!stood){setUnitFlag(kLocalUnitFlagImmuneToPc,true);setUnitFlag(kLocalUnitFlagNotSelectable,true);setReactState(0);}
    }
    void reset() override {
        LocalBossAI::reset();
        if(engaged()||me().dead)return;
        empowered=false;evading=false;
        if(stood)setReactState(2);
    }
    std::vector<LocalRealmNpc*> others() {
        std::vector<LocalRealmNpc*> out;
        for(const uint32_t e:{icc2::kKeleseth,icc2::kTaldaram,icc2::kValanar})
            if(e!=me().entry)for(auto* m:creaturesWithEntry(e))out.push_back(m);
        return out;
    }
    bool councilValid() {
        for(const uint32_t e:{icc2::kKeleseth,icc2::kTaldaram,icc2::kValanar}) {
            auto* m=e==me().entry?&me():icc2::first(*this,e);
            if(!m||m->dead||m->smartEvadeRequested)return false;
        }
        return true;
    }
    void justEngagedWith(uint64_t) override {
        if(!councilValid()||!icc2::lowerSpireDone(*this)){enterEvadeModeOf(me());return;}
        setReactState(2);
        _justEngagedWith();
        sendEncounterUnit(kEncounterFrameEngage,me()); // P20 LAN272
        for(auto* o:others())if(!o->dead&&!o->smartEvadeRequested)doZoneInCombat(o);
        if(me().entry!=icc2::kValanar)doAction(kActionRemoveInvocation);
        events.reset();
        events.schedule(1,600000); // EVENT_BERSERK
        if(me().entry==icc2::kValanar)icc2orb::set(*this,true); // 4.1899 IN_PROGRESS: DATA_ORB_WHISPERER_ACHIEVEMENT 1
        startEvents();
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(!empowered){if(attacker)addThreat(attacker,damage);damage=0;return;}
        LocalBossAI::damageTaken(attacker,damage);
    }
    void justDied(uint64_t) override {
        events.reset();despawnSummons();
        sendEncounterUnit(kEncounterFrameDisengage,me()); // P20 LAN272
        if(!canDie)return;
        onDeath();
        for(auto* o:others())if(!o->dead)g.npcKillSelf(*o,players());
    }
    virtual void onDeath(){}
    void justReachedHome() override {canDie=true;sendEncounterUnit(kEncounterFrameDisengage,me());doAction(kActionRemoveInvocation);standUpHealth();} // P20 LAN272
    void enterEvadeMode() override {
        if(evading)return;
        canDie=false;evading=true;
        me().health=me().maxHealth;
        doAction(kActionRemoveInvocation);
        for(auto* o:others())if(!o->dead)doActionOf(*o,kActionEvade);
        LocalBossAI::enterEvadeMode();
        evading=false;
    }
    void doAction(int32_t action) override {
        switch(action) {
            case kActionStandUp:
                stood=true;
                setUnitFlag(kLocalUnitFlagImmuneToPc,false);setUnitFlag(kLocalUnitFlagNotSelectable,false);
                setReactState(2);
                doAction(kActionRemoveInvocation);
                standUpHealth();
                break;
            case kActionCastInvocation:talk(invocationSay());empowered=true;break;
            case kActionRemoveInvocation:empowered=false;break;
            case kActionEvade:if(!evading)enterEvadeModeOf(me());break;
            default:break;
        }
    }
    /// DoSpellAttackIfReady: the spell attack on the victim each attack period, in place of melee.
    void spellAttack(uint32_t diff) {
        spellAttackTimer-=float(diff)/1000.f;
        if(spellAttackTimer>0.f||!victim())return;
        if(doCastVictim(lance()))spellAttackTimer=g.npcAttackSeconds(me());
    }
    virtual void executeEvent(uint32_t){}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()){executeEvent(id);if(casting())return;}
        spellAttack(diff);
    }
};

// port 37972 boss_prince_keleseth_icc Northrend/IcecrownCitadel/boss_blood_prince_council.cpp
/// 4.1584 boss_prince_keleseth_icc (see PortBloodPrince): Shadow Lance 71405 (empowered 71815) as his spell attack;
/// Berserk 26662 with its emote at 10 min; Shadow Resonance at 10-15 s (10-15 s) with his line. Slay and death lines.
/// Deviation: Shadow Resonance 71943 (its summon) is the port summoning one Dark Nucleus 38369 at a random point 5-15 yd
/// from him (the spell's single summon at TARGET_DEST_CASTER_RANDOM) after its 1.5 s cast.
struct PortPrinceKeleseth : PortBloodPrince {
    enum : uint8_t { kSayInvocation=0, kSaySpecial=2, kSayKill=3, kEmoteBerserk=4, kSayDeath=5 };
    enum : uint32_t { evBerserk=1, evShadowResonance=5, evResonanceCast=6 };
    using PortBloodPrince::PortBloodPrince;
    uint32_t lance() const override {return empowered?71815:71405;}
    uint8_t invocationSay() const override {return kSayInvocation;}
    void startEvents() override {
        events.schedule(evShadowResonance,urand(10000,15000));
        if(isHeroic())addAura(72998,guid); // 4.1895 IsHeroic(): AddAura(SPELL_SHADOW_PRISON) (its damage is Valanar's, below)
    }
    void onDeath() override {talk(kSayDeath);}
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSayKill);}
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evBerserk:doCastSelf(icc2::kBerserk,true);talk(kEmoteBerserk);break;
            case evShadowResonance:talk(kSaySpecial);holdChase(true);events.schedule(evResonanceCast,1500);events.repeat(urand(10000,15000));break;
            case evResonanceCast: {
                holdChase(false);
                const float a=float(urand(0,628))/100.f,d=float(urand(5,15));
                summon(icc2::kDarkNucleus,me().x+d*std::cos(a),me().y+d*std::sin(a),me().z,a,kLocalSummonTimed,75000);
                break;
            }
            default:break;
        }
    }
};

// port 37973 boss_prince_taldaram_icc Northrend/IcecrownCitadel/boss_blood_prince_council.cpp
/// 4.1584 boss_prince_taldaram_icc (see PortBloodPrince): his spell attack is his melee (DoMeleeAttackIfReady - the
/// reference gives him no spell attack); Berserk 26662 with its emote at 10 min; Glittering Sparks on his victim at 15-25 s
/// (15-25 s); Conjure Flame at 20 s (empowered: Conjure Empowered Flame every 15 s, else 20-25 s) with his line. The ball
/// is summoned 5 yd above him, his emote names its target and it chases it (ACTION_FLAME_BALL_CHASE). Slay line, death
/// emote.
/// Deviations: Glittering Sparks 71806 (its 71807) is carried - four ticks of 3230-3570 fire, 2 s apart, on the victim (no
/// slow). Conjure Flame 71718 / 72040 (spell_taldaram_summon_flame_ball) are the port summoning the Ball of Flame 38332 /
/// Ball of Inferno Flame 38451 after their 3 s cast; the ball's target is a random character within 150 yd.
struct PortPrinceTaldaram : PortBloodPrince {
    enum : uint8_t { kSayInvocation=0, kSaySpecial=2, kEmoteFlame=3, kSayKill=4, kEmoteBerserk=5, kEmoteDeath=6 };
    enum : uint32_t { evBerserk=1, evGlitteringSparks=5, evConjureFlame=6, evFlameCast=7, evSparksTick=8 };
    uint64_t sparksOn=0; uint32_t sparksTicks=0; bool flameEmpowered=false;
    using PortBloodPrince::PortBloodPrince;
    uint8_t invocationSay() const override {return kSayInvocation;}
    void startEvents() override {
        events.schedule(evGlitteringSparks,urand(15000,25000));events.schedule(evConjureFlame,20000);
        if(isHeroic())addAura(72998,guid); // 4.1895 IsHeroic(): AddAura(SPELL_SHADOW_PRISON)
    }
    void onDeath() override {talk(kEmoteDeath);}
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSayKill);}
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evBerserk:doCastSelf(icc2::kBerserk,true);talk(kEmoteBerserk);break;
            case evGlitteringSparks:sparksOn=victim();sparksTicks=4;events.schedule(evSparksTick,2000);events.repeat(urand(15000,25000));break;
            case evSparksTick:
                if(auto* p=playerUnit(sparksOn);p&&sparksTicks){icc::carriedDamage(*this,*p,71807,4,3230,3570);if(--sparksTicks)events.repeat(2000);}
                break;
            case evConjureFlame:
                flameEmpowered=empowered;
                talk(kSaySpecial);holdChase(true);events.schedule(evFlameCast,3000);
                events.repeat(flameEmpowered?15000:urand(20000,25000));
                break;
            case evFlameCast: {
                holdChase(false);
                auto t=icc2::randomPlayers(*this,1,[&](const LocalRealmPlayer& p){return distance2(p.x,p.y,p.z,me().x,me().y,me().z)<=150.f*150.f;});
                if(auto* b=summon(flameEmpowered?icc2::kBallOfInferno:icc2::kBallOfFlame,me().x,me().y,me().z+5.f,me().orientation,kLocalSummonTimed,60000);b&&!t.empty()) {
                    talk(kEmoteFlame,t[0]->guid);
                    setDataOn(*b,1,icc2::lo32(t[0]->guid));setDataOn(*b,2,icc2::hi32(t[0]->guid));
                    doActionOf(*b,-3833201); // ACTION_FLAME_BALL_CHASE
                }
                break;
            }
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()){executeEvent(id);if(casting())return;}
        if(!events.has(evFlameCast))doMeleeAttackIfReady();
    }
};

// port 37970 boss_prince_valanar_icc Northrend/IcecrownCitadel/boss_blood_prince_council.cpp
/// 4.1584 boss_prince_valanar_icc (BossAI for the council; see PortBloodPrince): the council's state - NOT_STARTED at reset,
/// IN_PROGRESS at the pull, DONE at his death, FAIL when he is home. His spell attack is his melee; Berserk 26662 with his
/// line at 10 min; Kinetic Bomb at 18-24 s (30.5 s) with his line; Shock Vortex at 15-20 s - empowered: Empowered Shock
/// Vortex every 30 s with his emote, else Shock Vortex on a random character every 18-23 s; Invocation of Blood at 45 s
/// (46 s): the Invocation passes Valanar -> a random one of Keleseth / Taldaram -> the other -> Valanar ..., the next
/// prince takes the current one's health, the current one drops to 1 health, and the next one's line and emote; a prince
/// out of combat makes him evade. Slay and death lines.
/// Deviations:
///  * Kinetic Bomb Target 72053 / Kinetic Bomb 72080 are the port summoning the Kinetic Bomb Target 38458 at a random point
///    within 30 yd of him and the Kinetic Bomb 38454 20 yd above it (see PortKineticBomb).
///  * Shock Vortex 72037 (refused) is the port summoning the Shock Vortex 38422 at the target; 4.5 s later (the explode
///    event) Shock Vortex Periodic 71945 is carried - every 1.5 s until the vortex goes (30 s) the characters within 12 yd
///    of it take 71944's 8000 physical; no knockback.
///  * Empowered Shock Vortex 72039 is carried: 5000 physical to every character within 30 yd; no knockback.
///  * The invocation visuals 71070 / 71080 / 71081 are not cast; the next prince's ACTION_CAST_INVOCATION is sent directly.
///  * 4.1895 heroic Shadow Prison (IsHeroic: 72998 on each prince, 73001's periodic dummy on every character): carried by the
///    port - every second a character that moved since the last tick takes 72999, 350 shadow plus 500 per Shadow Prison
///    stack it then holds (spell_blood_council_shadow_prison_damage); a stack lasts 10 s, each hit refreshes them.
///  * 4.1895 Kinetic Bomb repeats at 20.5 s in the 25-player raid (Is25ManRaid), 30.5 s otherwise.
struct PortPrinceValanar : PortBloodPrince {
    enum : uint8_t { kSayInvocation=0, kEmoteInvocation=1, kSaySpecial=2, kEmoteShockVortex=3, kSayKill=4, kSayBerserk=5, kSayDeath=6 };
    enum : uint32_t { evBerserk=1, evInvocation=5, evKineticBomb=6, evShockVortex=7 };
    struct Vortex { uint64_t guid; uint32_t armMs,tickMs; };
    std::vector<Vortex> vortices;
    uint32_t order[3]{icc2::kValanar,icc2::kKeleseth,icc2::kTaldaram};
    uint8_t index=0;
    struct Prison { float x,y,z; uint32_t stacks,expireMs; };
    std::map<uint64_t,Prison> prison; bool prisonActive=false; uint32_t prisonTickMs=1000;
    using PortBloodPrince::PortBloodPrince;
    /// 4.1895 Shadow Prison's tick (spell_blood_council_shadow_prison_aura: a moving character casts 72999 on itself).
    void prisonTick(uint32_t diff) {
        if(!prisonActive)return;
        for(auto& [id,s]:prison)s.expireMs=s.expireMs>diff?s.expireMs-diff:0;
        if(prisonTickMs>diff){prisonTickMs-=diff;return;}
        prisonTickMs=1000;
        for(auto* p:icc::instancePlayers(*this)) {
            auto it=prison.find(p->guid);
            if(it==prison.end()){prison[p->guid]={p->x,p->y,p->z,0,0};continue;}
            auto& s=it->second;
            const bool moved=distance2(s.x,s.y,s.z,p->x,p->y,p->z)>0.01f;
            s.x=p->x;s.y=p->y;s.z=p->z;
            if(!s.expireMs)s.stacks=0;
            if(!moved)continue;
            s.stacks=std::min<uint32_t>(s.stacks+1,99);s.expireMs=10000;
            icc::carriedDamage(*this,*p,72999,32,350u+500u*s.stacks);
        }
    }
    void standUpHealth() override {me().health=me().maxHealth;doAction(kActionCastInvocation);}
    uint8_t invocationSay() const override {return kSayInvocation;}
    void startEvents() override {
        index=0;
        order[1]=urand(0,1)?icc2::kKeleseth:icc2::kTaldaram;order[2]=order[1]==icc2::kKeleseth?icc2::kTaldaram:icc2::kKeleseth;
        events.schedule(evKineticBomb,urand(18000,24000));events.schedule(evShockVortex,urand(15000,20000));
        events.schedule(evInvocation,45000);
        prison.clear();prisonActive=false;prisonTickMs=1000;
        if(isHeroic()){addAura(72998,guid);prisonActive=true;} // 4.1895 IsHeroic(): AddAura(SHADOW_PRISON) + SHADOW_PRISON_DUMMY
    }
    void onDeath() override {talk(kSayDeath);_justDied();vortices.clear();prison.clear();prisonActive=false;}
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSayKill);}
    void justReachedHome() override {
        PortBloodPrince::justReachedHome();
        setBossState(icc2::kBossCouncil,kLocalBossFail);
    }
    void reset() override {
        PortBloodPrince::reset();
        if(engaged()||me().dead)return;
        vortices.clear();prison.clear();prisonActive=false;
        if(bossState(icc2::kBossCouncil)!=kLocalBossDone)setBossState(icc2::kBossCouncil,kLocalBossNotStarted);
    }
    LocalRealmNpc* prince(uint32_t entry){return entry==me().entry?&me():icc2::first(*this,entry);}
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evBerserk:doCastSelf(icc2::kBerserk,true);talk(kSayBerserk);break;
            case evInvocation: {
                auto* cur=prince(order[index]);
                index=uint8_t((index+1)%3);
                auto* next=prince(order[index]);
                if(!cur||!next||!creatureEngaged(*cur)||!creatureEngaged(*next)){enterEvadeModeOf(me());return;}
                next->health=std::max<uint32_t>(1,cur->health);
                doActionOf(*cur,kActionRemoveInvocation);
                cur->health=1;
                doActionOf(*next,kActionCastInvocation);
                talkOf(*next,kEmoteInvocation);
                events.repeat(46000);
                break;
            }
            case evKineticBomb: {
                const float a=float(urand(0,628))/100.f,d=float(urand(0,30));
                const float x=me().x+d*std::cos(a),y=me().y+d*std::sin(a),z=me().z;
                summon(icc2::kKineticBombTarget,x,y,z,0.f,kLocalSummonTimed,70000);
                summon(icc2::kKineticBomb,x,y,z+20.f,0.f,kLocalSummonTimed,70000);
                talk(kSaySpecial);
                events.repeat(is25ManRaid()?20500:30500); // 4.1895 Is25ManRaid() ? 20.5 s : 30.5 s
                break;
            }
            case evShockVortex:
                if(empowered) {
                    icc2::damageAround(*this,me().x,me().y,me().z,30.f,72039,1,5000,5000);
                    talk(kEmoteShockVortex);
                    events.repeat(30000);
                } else {
                    if(const uint64_t t=selectTarget(Select::Random,0,0.f,true)) {
                        float x,y,z;
                        if(unitPosition(t,x,y,z))if(auto* sv=summon(icc2::kShockVortex,x,y,z,0.f,kLocalSummonTimed,30000))vortices.push_back({sv->guid,4500,0});
                    }
                    events.repeat(urand(18000,23000));
                }
                break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        for(auto& v:vortices) {
            auto* m=g.npc(v.guid);
            if(!icc::alive(m)){v.guid=0;continue;}
            if(v.armMs){v.armMs=v.armMs>diff?v.armMs-diff:0;continue;}
            if(v.tickMs>diff){v.tickMs-=diff;continue;}
            v.tickMs=1500;
            icc2::damageAround(*this,m->x,m->y,m->z,12.f,71944,1,8000,8000);
        }
        std::erase_if(vortices,[](const Vortex& v){return !v.guid;});
        prisonTick(diff);
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()){executeEvent(id);if(casting())return;}
        doMeleeAttackIfReady();
    }
};

// port 38004 npc_blood_queen_lana_thel Northrend/IcecrownCitadel/boss_blood_prince_council.cpp
/// 4.1584 npc_blood_queen_lana_thel (the council's intro, ScriptedAI): hidden once the council is done; the first
/// character within 100 yd starts the intro - her first line; 14 s later her second line, the flight to the intro's end
/// point (hidden on arrival) and the three princes' ACTION_STAND_UP.
/// Deviations: the Floating Trigger 30298 with the OOC invocation visual is not summoned; her flight is a point move.
struct PortLanaThelIntro : LocalCreatureAI {
    enum : uint8_t { kSayIntro1=0, kSayIntro2=1 };
    enum : uint32_t { evIntro1=1 };
    static constexpr uint32_t kPointIntroDespawn=380040;
    bool introDone=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        events.reset();sightAggro=false;setReactState(0);
        if(bossState(icc2::kBossCouncil)==kLocalBossDone){setVisible(false);introDone=true;}
        else setVisible(true);
    }
    void moveInLineOfSight(uint64_t who) override {
        if(introDone)return;
        auto* p=playerUnit(who);
        if(!p||distance2(p->x,p->y,0.f,me().x,me().y,0.f)>100.f*100.f)return;
        introDone=true;
        talk(kSayIntro1);
        events.setPhase(1);events.schedule(evIntro1,14000);
    }
    void movementInform(uint32_t type,uint32_t id) override {if(type==kLocalMotionPoint&&id==kPointIntroDespawn)setVisible(false);}
    void updateAI(uint32_t diff) override {
        if(!events.phaseMask())return;
        events.update(diff);
        if(events.execute()==evIntro1) {
            talk(kSayIntro2);
            movePoint(kPointIntroDespawn,4660.490f,2769.200f,430.0f);
            events.reset();
            for(const uint32_t e:{icc2::kKeleseth,icc2::kTaldaram,icc2::kValanar})
                for(auto* m:creaturesWithEntry(e))if(!m->dead)doActionOf(*m,PortBloodPrince::kActionStandUp);
        }
    }
};

// port 38369 npc_dark_nucleus Northrend/IcecrownCitadel/boss_blood_prince_council.cpp
/// 4.1584 npc_dark_nucleus (ScriptedAI): defensive; a direct hit from anyone but its victim makes that one its only threat;
/// every second, its victim within 15 yd without its resistance gets Shadow Resonance Resist. It despawns at death.
/// Deviations: hover is not shown; Shadow Resonance 72980 (its aura) and Shadow Resonance Resist 71822 are refused - the
/// resist is carried as its periodic damage, 1000 shadow every 3 s on its victim while within 15 yd (no shadow
/// resistance, no reduction of the princes' shadow damage).
struct PortDarkNucleus : LocalCreatureAI {
    uint32_t tickMs=3000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(1);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(!attacker||attacker==guid||attacker==victim())return;
        resetAllThreat();addThreat(attacker,500000000);
    }
    void justDied(uint64_t) override {despawnOrUnsummon(me());}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(tickMs>diff){tickMs-=diff;return;}
        tickMs=3000;
        if(auto* v=playerUnit(victim());v&&distance2(v->x,v->y,v->z,me().x,me().y,me().z)<225.f)icc::carriedDamage(*this,*v,71822,32,1000);
    }
};

// port 38332 npc_ball_of_flame Northrend/IcecrownCitadel/boss_blood_prince_council.cpp
// port 38451 npc_ball_of_flame Northrend/IcecrownCitadel/boss_blood_prince_council.cpp
/// 4.1584 npc_ball_of_flame (ScriptedAI): no sight aggro; ACTION_FLAME_BALL_CHASE (out of combat): it chases the target
/// Taldaram gave it (else a random character within 150 yd; none - it despawns). On reaching it (the chase's arrival) it
/// stops, casts Flames 71393 and goes 1 s later.
/// Deviations: Ball of Flames Proc 71756 and the Ball of Inferno Flame's Ball of Flames Periodic 71709 are not carried
/// (the inferno ball's stacks and trail); flight is not shown; its chase is a point move to the target every 0.5 s, 5 yd
/// above it, and it explodes within 2 yd of the target (2D).
struct PortBallOfFlame : LocalCreatureAI {
    void damageDealt(uint64_t victim,uint32_t& damage) override {icc2orb::dealt(*this,victim,damage);} // 4.1899 DamageDealt
    uint32_t targetLo=0,targetHi=0,goneMs=0,followMs=0;
    uint64_t target=0;
    bool exploded=false,started=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);}
    void setData(uint32_t type,uint32_t data) override {if(type==1)targetLo=data;else if(type==2)targetHi=data;}
    void doAction(int32_t action) override {
        if(action!=-3833201||started)return;
        target=(uint64_t(targetHi)<<32)|targetLo;
        if(!playerUnit(target))target=selectNearbyPlayer(150.f);
        if(!target){despawnOrUnsummon(me());return;}
        started=true;
    }
    void updateAI(uint32_t diff) override {
        if(exploded){if(goneMs>diff)goneMs-=diff;else despawnOrUnsummon(me());return;}
        if(!started)return;
        auto* p=playerUnit(target);
        if(!p||p->dead){despawnOrUnsummon(me());return;}
        if(distance2(p->x,p->y,0.f,me().x,me().y,0.f)<=4.f) {
            exploded=true;stopMoving();setReactState(0);
            doCastSelf(71393,true);
            goneMs=1000;
            return;
        }
        if(followMs>diff)followMs-=diff;else{followMs=500;movePoint(1,p->x,p->y,p->z+5.f);}
    }
};

// port 38454 npc_kinetic_bomb Northrend/IcecrownCitadel/boss_blood_prince_council.cpp
/// 4.1584 npc_kinetic_bomb (NullCreatureAI): it walks down to the ground below it and despawns after 1 min; a character's
/// hit (spell_blood_council_kinetic_bomb's ACTION_KINETIC_BOMB_JUMP) sends it 60 yd up from where it is (at run speed)
/// and it falls on 3 s later; on reaching the ground Kinetic Bomb Explosion 72052 and it goes 1 s later.
/// Deviation: a hit is any damage the bomb takes (the reference's knockback spell 72087 is the hit's own effect); the bomb
/// takes no damage; the ground is the height it was summoned 20 yd above.
struct PortKineticBomb : LocalCreatureAI {
    static constexpr uint32_t kPointGround=1,kPointUp=2;
    float x=0,y=0,groundZ=0;
    uint32_t despawnMs=60000,fallMs=0;
    bool started=false,exploded=false,jumping=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);setCombatMovement(false);}
    void damageTaken(uint64_t,uint32_t& damage) override {
        damage=0;
        if(exploded||jumping)return;
        jumping=true;stopMoving();
        me().npcWalking=false;
        movePoint(kPointUp,x,y,me().z+60.f);
        fallMs=3000;
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=kPointGround||exploded)return;
        exploded=true;
        doCastSelf(72052,true);
        despawnMs=1000;
    }
    void updateAI(uint32_t diff) override {
        if(!started) {
            started=true;
            x=me().x;y=me().y;groundZ=me().z-20.f;
            me().npcWalking=true;movePoint(kPointGround,x,y,groundZ);
        }
        if(fallMs){if(fallMs>diff)fallMs-=diff;else{fallMs=0;jumping=false;me().npcWalking=true;movePoint(kPointGround,x,y,groundZ);}}
        if(despawnMs>diff)despawnMs-=diff;else despawnOrUnsummon(me());
    }
};

// ================================================================ Blood-Queen Lana'thel

// port 37955 boss_blood_queen_lana_thel Northrend/IcecrownCitadel/boss_blood_queen_lana_thel.cpp
/// 4.1584 boss_blood_queen_lana_thel (BossAI). The pull needs the Crimson Hall's requirements (the council done) and her
/// visible, else she evades. Shroud of Sorrow 70986 on herself, zone combat, the aggro line, IN_PROGRESS. Berserk 26662
/// with her emote and line at 5.5 min; Vampiric Bite at 15 s on the top of her threat list that is not her victim nor a
/// vampire (her line); Blood Mirror every 2.5 s (her victim and the character nearest to it - her offtank); Delirious
/// Slash 71623 at 10-12 s (20-24 s) on the offtank within 10 yd, else her victim within 10 yd (else retried in 5 s);
/// Pact of the Darkfallen at 20 s (30 s) on two random characters who are neither tank (her line when two); Swarming
/// Shadows at 30 s (30 s) on a random character who is neither tank nor in a pact (her emote names it, her line);
/// Twilight Bloodbolt at 15-25 s (10-15 s) on two random characters who are neither tank nor in a pact; the air phase at
/// 124 s (120 s): passive, the run to the room's centre, Incite Terror 73070, 2.5 s later the flight up; there Bloodbolt
/// Whirl with her line, 7 s later the flight down; on the ground she attacks again, Pact rescheduled to 5 s and Swarming
/// Shadows to 20 s. While passive the targeted abilities wait 5 s. Slay and death lines; FAIL when she resets in progress.
/// Deviations:
///  * Vampiric Bite 71726 (spell_blood_queen_vampiric_bite) is carried as its 8325-9675 physical; the bitten character is
///    a vampire (Essence of the Blood Queen 70867, the port's mark: no damage bonus, no heal). 4.1900 the bitten character
///    joins _vampires (WasVampire, cleared at her reset) for Once Bitten Twice Shy, kept as the character mark 12780 that
///    localInstanceCriteriaMeet reads with the spawn mode.
///  * 4.1900 the vampires' own bites: when the Essence (75 s, 60 s in 25 player) runs out during the fight the character gets
///    Frenzied Bloodthirst 70877 / 71474 (15 s, 10 s in 25 player; her bloodthirst emote at it). Its Vampiric Bite (70946 /
///    71475 / 71476 / 71477, the override spell) reaches her script as the character's cast (playerOverrideCast): only while
///    she is in progress, at a character within 5 yd who is no vampire (spell_blood_queen_vampiric_bite CheckTarget); it deals
///    8325-9675 physical (10175-11825 in heroic, carried as hers), the bitten becomes a vampire (70867, _vampires), the biter's
///    bloodthirst ends and its Essence starts again (70879); with Gushing Wound at three stacks it gets Thirst Quenched 72154
///    (6 min) instead, else one more stack. 4.1900 the bloodthirst sets the character's override spells id 241 (the client's
///    override action bar with the bite, LAN263) and its end clears it. A bloodthirst that runs out while she lives and fights is her mind-control line and
///    Uncontrollable Frenzy 70923, carried as the hold stand-in until the fight ends (no attacks for her). The override action
///    bar itself (OverrideSpellData 241 in PLAYER_FIELD_BYTES2) is not sent: the client has no button for the bite.
///  * 4.1900 a character wearing Shadow's Edge who damages her puts Shadow's Fate 71169 on her (gone at her reset); at her death
///    in 25 player with it, the Blood Infusion credit 72934 (QUEST_COMPLETE 24756, ReqTargetAura Thirst Quenched) completes the
///    quest of the instance's characters with Thirst Quenched.
///  * 4.1900 Blood Mirror 70821 / 70838 is carried: every 2.5 s the living character nearest her victim (not the victim) is the
///    offtank when both stand within 39 yd of the victim (else none); the damage she deals the tank is dealt again to the
///    offtank (SPELL_AURA_SHARE_DAMAGE_PCT 100, shadow; damage from other sources is not mirrored). At a new pair in 25 player
///    the offtank with Blood Infusion (24756) incomplete, Shadow's Edge 49888 worn (Unsated Craving), no Thirst Quenched and
///    no Gushing Wound gets Gushing Wound 72132: 1388-1612 physical per stack every second while she fights (its -10 % is not
///    carried).
///  * Pact of the Darkfallen 71340 (spell_blood_queen_pact_of_the_darkfallen and its damage aura) is carried: for 28 s every
///    second each member takes 71341's 5000 shadow times (0.5 + 0.1 per full ten ticks); when all members stand within 5 yd
///    of each other the pact ends for all. 4.1899 the aura ticks every 0.5 s and deals on the odd ticks, so the ten ticks are
///    5 s; heroic adds 0.2 (spell_blood_queen_pact_of_the_darkfallen_dmg_aura: herobonus).
///  * Swarming Shadows 71264 is carried: for 6 s its target leaves a shadow pool every second; each pool stays 30 s (the
///    port's estimate) and every second the characters within 4 yd take 71268's 2925-3075 shadow.
///  * Twilight Bloodbolt 71818 and Bloodbolt Whirl 71772 (its 71446 bolts, spell_blood_queen_bloodbolt) are carried as
///    9250-10750 shadow/arcane on the target; the whirl hits two characters not yet hit in this air phase at each of its
///    three 2 s ticks. The takeoff and landing are point moves.
///  * 4.1900 the Infiltrator Minchar event (Blood Quickening, 24874 / 24879): at the pull _creditBloodQuickening is the instance's
///    DATA_BLOOD_QUICKENING_STATE IN_PROGRESS; her death then sets it DONE, gives every character of the instance the kill
///    credit of Infiltrator Minchar 38558 (Blood Quickening Credit 39123 in 25 player) and sends Minchar down to the floor.
///    When the 30 minutes run out (ACTION_KILL_MINCHAR) she flies to him (GoToMinchar: DONE, passive) and Annihilate 71322
///    kills him, then home - during her fight the flag waits for her evade. Her evade kills the characters in Uncontrollable
///    Frenzy. The execution time's world state timer is not shown.
struct PortBloodQueenLanaThel : LocalBossAI {
    enum : uint8_t { kSayAggro=0, kSayVampiricBite=1, kSayMindControl=2, kEmoteBloodthirst=3, kSaySwarmingShadows=4, kEmoteSwarmingShadows=5, kSayPact=6, kSayAirPhase=7,
                     kSayKill=8, kSayBerserk=10, kSayDeath=11, kEmoteBerserkRaid=12 };
    enum : uint32_t { evBerserk=1, evVampiricBite=2, evBloodMirror=3, evDeliriousSlash=4, evPact=5, evSwarmingShadows=6,
                      evTwilightBloodbolt=7, evAirPhase=8, evAirStartFlying=9, evAirFlyDown=10, evWhirlTick=11 };
    static constexpr uint32_t kPointCenter=1,kPointAir=2,kPointGround=3;
    static constexpr float kCenter[3]={4595.7090f,2769.4190f,400.6368f},kAir[3]={4595.7090f,2769.4190f,422.3893f};
    struct PactMember { uint64_t guid; };
    std::unordered_map<uint64_t,uint32_t> vampires; // guid -> ms left
    std::vector<uint64_t> pact;
    uint32_t pactLeftMs=0,pactTickMs=1000,pactTicks=0,swarmLeftMs=0,swarmDropMs=0,whirlTicks=0;
    uint64_t swarmTarget=0,offtank=0,tank=0;
    bool mirroring=false;
    std::unordered_set<uint64_t> uncontrollableFrenzy; // characters in Uncontrollable Frenzy 70923
    bool frenzied(uint64_t p) const {return uncontrollableFrenzy.count(p)!=0;}
    // the Shadowmourne Blood Infusion step: Gushing Wound stacks (and its tick) and Thirst Quenched expiry (g.now)
    std::unordered_map<uint64_t,uint8_t> gushingWound;
    uint32_t gushingTickMs=1000;
    std::unordered_map<uint64_t,double> thirstQuenched;
    bool hasThirstQuenched(uint64_t p) const {const auto it=thirstQuenched.find(p);return it!=thirstQuenched.end()&&it->second>g.now;}
    static bool wearsShadowsEdge(const LocalRealmPlayer& p){return std::find(p.equipment.begin(),p.equipment.end(),49888u)!=p.equipment.end();}
    std::vector<LocalIccPatch> pools;
    std::vector<uint64_t> bloodbolted;
    bool passive=false,enteredCombat=false;
    bool creditBloodQuickening=false,killMinchar=false,goingToMinchar=false; // 4.1900 the Minchar event
    static constexpr uint32_t kMinchar=38558,kPointMinchar=4;
    static constexpr float kMincharPos[3]={4629.3711f,2782.6089f,424.6390f};
    using LocalBossAI::LocalBossAI;
    void cleanAuras() {
        vampires.clear();pact.clear();pactLeftMs=0;pools.clear();swarmLeftMs=0;
        for(const auto& [id,ms]:bloodthirst)setOverrideSpells(id,0);
        bloodthirst.clear();
        for(const auto id:uncontrollableFrenzy)releasePlayer(id,70923);
        uncontrollableFrenzy.clear();
    }
    // Frenzied Bloodthirst (guid -> ms left), Shadow's Fate on her
    std::unordered_map<uint64_t,uint32_t> bloodthirst;
    static constexpr uint32_t kOverrideFrenziedBloodthirst=241; // 70877 / 71474 EFFECT_0 SPELL_AURA_OVERRIDE_SPELLS misc value
    /// AuraEffect::HandleAuraOverrideSpells: PLAYER_FIELD_BYTES2's override spells id (0 at the aura's removal).
    void setOverrideSpells(uint64_t player,uint32_t id){if(auto* c=playerUnit(player))c->overrideSpellsId=id;}
    bool shadowsFate=false;
    uint32_t essenceMs(){return raidMode<uint32_t>(75000,60000,75000,60000);} // [spell-difficulty value] 70867 / 70879 durations
    uint32_t bloodthirstMs(){return raidMode<uint32_t>(15000,10000,15000,10000);} // [spell-difficulty value] 70877 / 71474
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(const auto* a=playerUnit(attacker);a&&damage&&wearsShadowsEdge(*a))shadowsFate=true; // Unsated Craving's Shadow's Fate
        LocalBossAI::damageTaken(attacker,damage);
    }
    /// spell_blood_queen_vampiric_bite: CheckTarget, then OnCast at the bitten character.
    bool playerOverrideCast(uint64_t player,uint32_t spell,uint64_t target,std::string& result,bool& cast) override {
        if(spell!=70946u&&spell!=71475u&&spell!=71476u&&spell!=71477u)return false;
        if(!bloodthirst.count(player))return false; // no override spell given: the spellbook's answer
        auto* biter=playerUnit(player);auto* bitten=playerUnit(target);
        if(!biter||!bitten||bitten==biter||bitten->dead||bitten->mapId!=me().mapId||bitten->instanceId!=me().instanceId){result="Invalid target";return true;}
        if(isVampire(bitten->guid)){result="You can't target vampires";return true;} // SPELL_CUSTOM_ERROR_CANT_TARGET_VAMPIRES
        if(!engaged()||bossState(icc2::kBossLanaThel)!=kLocalBossInProgress){result="You can't do that right now";return true;}
        if(distance2(biter->x,biter->y,biter->z,bitten->x,bitten->y,bitten->z)>5.f*5.f){result="Out of range";return true;}
        icc::carriedDamage(*this,*bitten,spell,1,isHeroic()?urand(10175,11825):urand(8325,9675)); // [spell-difficulty value] the bite's own damage
        bloodthirst.erase(player);setOverrideSpells(player,0); // RemoveAura(AURA_REMOVE_BY_ENEMY_SPELL)
        vampires[player]=essenceMs(); // SPELL_ESSENCE_OF_THE_BLOOD_QUEEN_PLR
        if(auto it=gushingWound.find(player);it!=gushingWound.end()) {
            if(it->second==3){thirstQuenched[player]=g.now+360.0;gushingWound.erase(it);} // SPELL_THIRST_QUENCHED
            else ++it->second;
        }
        if(!bitten->dead){vampires[bitten->guid]=essenceMs();markCharacterCriteria(12780,bitten->guid);} // SetGUID(GUID_VAMPIRE)
        result="Cast: Vampiric Bite";cast=true;
        return true;
    }
    void reset() override {
        LocalBossAI::reset();
        if(engaged()||me().dead)return;
        offtank=0;tank=0;cleanAuras();passive=false;setReactState(2);
        clearCharacterCriteria(12780); // 4.1900 _vampires.clear() (Once Bitten Twice Shy's WasVampire)
        creditBloodQuickening=false;killMinchar=false;
        if(enteredCombat){enteredCombat=false;if(bossState(icc2::kBossLanaThel)!=kLocalBossDone)setBossState(icc2::kBossLanaThel,kLocalBossFail);}
    }
    void justEngagedWith(uint64_t) override {
        if(!icc2::lowerSpireDone(*this)||bossState(icc2::kBossCouncil)!=kLocalBossDone||me().npcHidden){enterEvadeModeOf(me());return;}
        enteredCombat=true;
        doCastSelf(70986,true);
        events.reset();
        events.schedule(evBerserk,330000);events.schedule(evVampiricBite,15000);events.schedule(evBloodMirror,2500);
        events.schedule(evDeliriousSlash,urand(10000,12000));events.schedule(evPact,20000);events.schedule(evSwarmingShadows,30000);
        events.schedule(evTwilightBloodbolt,urand(15000,25000));events.schedule(evAirPhase,is25ManRaid()?127000:124000); // 4.1871 Is25ManRaid() ? 127s : 124s
        cleanAuras();
        talk(kSayAggro);_justEngagedWith();
        creditBloodQuickening=g.icecrownBloodQuickening[me().instanceId].state==1; // 4.1900
    }
    /// 4.1900 the execution time's end (EVENT_UPDATE_EXECUTION_TIME at zero: DONE, ACTION_KILL_MINCHAR).
    void preUpdate(uint32_t diff) override {
        LocalBossAI::preUpdate(diff);
        auto it=g.icecrownBloodQuickening.find(me().instanceId);
        if(it==g.icecrownBloodQuickening.end()||it->second.state!=1||int64_t(std::time(nullptr))<it->second.endsAt)return;
        it->second.state=3;
        if(bossState(icc2::kBossLanaThel)==kLocalBossInProgress)killMinchar=true;else goToMinchar();
    }
    /// GoToMinchar: DONE, out of combat, flown to Minchar.
    void goToMinchar() {
        if(me().dead)return;
        g.icecrownBloodQuickening[me().instanceId].state=3;
        goingToMinchar=true;passive=true;setReactState(0);holdChase(true);stopMoving();
        movePoint(kPointMinchar,kMincharPos[0],kMincharPos[1],kMincharPos[2]);
    }
    void enterEvadeMode() override {
        for(auto* p:icc::instancePlayers(*this))if(!p->dead&&frenzied(p->guid))g.npcAuraDamage(me(),*p,70923,1,p->health,players(),true,false); /* Solo-Balance: a kill or a share of health, never scaled */ // Unit::Kill
        if(killMinchar&&!me().dead){killMinchar=false;LocalBossAI::enterEvadeMode();goToMinchar();return;}
        LocalBossAI::enterEvadeMode();
    }
    void justDied(uint64_t) override {
        _justDied();talk(kSayDeath);
        if(creditBloodQuickening) { // 4.1900 the Minchar event won
            g.icecrownBloodQuickening[me().instanceId].state=3;
            for(auto* p:icc::instancePlayers(*this))g.npcKillCredit(*p,is25ManRaid()?39123u:kMinchar); // KilledMonsterCredit
            if(auto* m=findNearestCreature(kMinchar,200.f,true)){m->npcEmoteState=0;m->npcEmoteStateSet=true;g.npcMovePoint(*m,0,4629.3711f,2782.6089f,401.5301f);}
        }
        if(is25ManRaid()&&shadowsFate) // DoCastAOE(SPELL_BLOOD_INFUSION_CREDIT)
            for(auto* p:icc::instancePlayers(*this))if(hasThirstQuenched(p->guid)&&localQuestIncomplete(*p,24756))
                g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|24756u,0,1});
        cleanAuras();
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSayKill);}
    bool isVampire(uint64_t p) const {return vampires.count(p)!=0||bloodthirst.count(p)!=0;} // IsVampire: Essence or Frenzied Bloodthirst
    /// SPELL_AURA_SHARE_DAMAGE_PCT of Blood Mirror on the tank (cast by the offtank): the offtank takes the tank's damage again.
    void damageDealt(uint64_t victim_,uint32_t& damage) override {
        if(mirroring||!damage||!tank||victim_!=tank||!offtank||offtank==tank)return;
        if(auto* o=playerUnit(offtank);o&&!o->dead){mirroring=true;icc::carriedDamage(*this,*o,70821,32,damage);mirroring=false;}
    }
    bool inPact(uint64_t p) const {return std::find(pact.begin(),pact.end(),p)!=pact.end();}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        if(id==kPointMinchar&&goingToMinchar) { // POINT_MINCHAR: Annihilate, home, Reset
            goingToMinchar=false;
            if(auto* m=findNearestCreature(kMinchar,100.f,true))g.npcKillSelf(*m,players());
            passive=false;holdChase(false);enterEvadeModeOf(me());
            return;
        }
        switch(id) {
            case kPointCenter:
                doCastSelf(73070);
                events.schedule(evAirPhase,is25ManRaid()?100000:120000);events.schedule(evAirStartFlying,2500); // 4.1871 Is25ManRaid() ? 100s : 120s
                break;
            case kPointAir:
                bloodbolted.clear();
                whirlTicks=3;events.schedule(evWhirlTick,2000);
                talk(kSayAirPhase);
                events.schedule(evAirFlyDown,7000);
                break;
            case kPointGround:
                passive=false;holdChase(false);setReactState(2);
                if(const uint64_t v=selectTarget(Select::MaxThreat))attackStart(me(),v);
                events.reschedule(evPact,5000);events.reschedule(evSwarmingShadows,20000);
                break;
            default:break;
        }
    }
    void carried(uint32_t diff) {
        if(!gushingWound.empty()) {
            std::erase_if(gushingWound,[&](const auto& e){const auto* p=playerUnit(e.first);return !p||p->dead;}); // death removes it
            if(gushingTickMs>diff)gushingTickMs-=diff;
            else {
                gushingTickMs+=1000-diff;
                for(const auto& [id,stacks]:gushingWound)if(auto* p=playerUnit(id))icc::carriedDamage(*this,*p,72132,1,uint32_t(stacks)*urand(1388,1612));
            }
        }
        for(auto& [p,ms]:vampires) {
            if(!ms)continue;
            ms=ms>diff?ms-diff:0;
            if(!ms)if(auto* c=playerUnit(p);c&&!c->dead){bloodthirst[p]=bloodthirstMs();c->overrideSpellsId=kOverrideFrenziedBloodthirst;talk(kEmoteBloodthirst,p);} // the Essence's periodic trigger
        }
        std::erase_if(vampires,[](const auto& e){return !e.second;});
        for(auto& [p,ms]:bloodthirst) {
            if(!ms)continue;
            ms=ms>diff?ms-diff:0;
            if(ms)continue;
            setOverrideSpells(p,0);
            if(auto* c=playerUnit(p);c&&!c->dead&&!me().dead) { // AURA_REMOVE_BY_EXPIRE while she lives and fights
                talk(kSayMindControl);
                uncontrollableFrenzy.insert(p);holdPlayer(*c,70923,3600000); // Uncontrollable Frenzy (charm): the hold stand-in
            }
        }
        std::erase_if(bloodthirst,[](const auto& e){return !e.second;});
        localIccPatchesUpdate(*this,pools,diff);
        if(swarmLeftMs) {
            swarmLeftMs=swarmLeftMs>diff?swarmLeftMs-diff:0;
            if(swarmDropMs>diff)swarmDropMs-=diff;
            else if(auto* p=playerUnit(swarmTarget)){swarmDropMs+=1000-diff;pools.push_back({p->x,p->y,p->z,4.f,30000,1000,1000,71268,32,2925,3075});}
        }
        if(!pact.empty()) {
            pactLeftMs=pactLeftMs>diff?pactLeftMs-diff:0;
            std::vector<LocalRealmPlayer*> members;
            for(const auto id:pact)if(auto* p=playerUnit(id);p&&!p->dead)members.push_back(p);
            bool together=members.size()>1;
            for(auto* a:members)for(auto* b:members)if(distance2(a->x,a->y,0.f,b->x,b->y,0.f)>25.f)together=false;
            if(!pactLeftMs||together||members.empty()){pact.clear();return;}
            if(pactTickMs>diff){pactTickMs-=diff;return;}
            pactTickMs+=1000-diff;
            ++pactTicks;
            const uint32_t auraTick=2u*pactTicks-1u; // the 0.5 s periodic's odd tick number
            const uint32_t dmg=uint32_t(5000.f*(0.5f+(isHeroic()?0.2f:0.f)+0.1f*float(auraTick/10u))); // 4.1899 herobonus
            for(auto* p:members)icc::carriedDamage(*this,*p,71341,32,dmg);
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        carried(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            const uint64_t v=victim();
            switch(id) {
                case evBerserk:talk(kEmoteBerserkRaid);talk(kSayBerserk);doCastSelf(icc2::kBerserk,true);break;
                case evVampiricBite: {
                    uint64_t best=0;uint64_t bestThreat=0;
                    for(const auto& e:me().threat) {
                        auto* p=playerUnit(e.guid);
                        if(!p||p->dead||p->guid==v||isVampire(p->guid))continue;
                        if(!best||e.amount>bestThreat){best=p->guid;bestThreat=e.amount;}
                    }
                    if(auto* p=playerUnit(best)){icc::carriedDamage(*this,*p,71726,1,8325,9675);vampires[p->guid]=essenceMs();markCharacterCriteria(12780,p->guid);talk(kSayVampiricBite);}
                    break;
                }
                case evBloodMirror: {
                    auto* victimPlayer=playerUnit(v);
                    LocalRealmPlayer* nearest=nullptr;float bestD=0.f;
                    if(victimPlayer)for(auto* p:icc::instancePlayers(*this)) { // alive, not the victim, not in Uncontrollable Frenzy
                        if(p==victimPlayer||p->dead||frenzied(p->guid))continue;
                        const float d=distance2(p->x,p->y,p->z,victimPlayer->x,victimPlayer->y,victimPlayer->z);
                        if(!nearest||d<bestD){bestD=d;nearest=p;}
                    }
                    if(victimPlayer&&nearest&&(v!=tank||nearest->guid!=offtank)) {
                        tank=0;offtank=0; // the previous pair's auras removed
                        if(bestD<=39.f*39.f&&distance2(me().x,me().y,me().z,victimPlayer->x,victimPlayer->y,victimPlayer->z)<=39.f*39.f) {
                            tank=v;offtank=nearest->guid;
                            if(is25ManRaid()&&localQuestIncomplete(*nearest,24756)&&wearsShadowsEdge(*nearest)&&
                               !hasThirstQuenched(nearest->guid)&&!gushingWound.count(nearest->guid))
                                gushingWound[nearest->guid]=1; // SPELL_GUSHING_WOUND
                        }
                    }
                    events.repeat(2500);
                    break;
                }
                case evDeliriousSlash: {
                    if(passive){events.repeat(5000);break;}
                    uint64_t t=0;
                    if(offtank&&withinDist(offtank,10.f))t=offtank;
                    else if(v&&withinDist(v,10.f))t=v;
                    if(!t){events.repeat(5000);break;}
                    doCast(t,71623);
                    events.repeat(urand(20000,24000));
                    break;
                }
                case evPact: {
                    if(passive){events.repeat(5000);break;}
                    auto list=icc2::randomPlayers(*this,is25ManRaid()?3:2,[&](const LocalRealmPlayer& p){return p.guid!=v&&p.guid!=offtank&&distance2(p.x,p.y,p.z,me().x,me().y,me().z)<10000.f;}); // 4.1871 RandomResize(Is25ManRaid() ? 3 : 2)
                    if(list.size()>1) {
                        talk(kSayPact);
                        pact.clear();for(auto* p:list)pact.push_back(p->guid);
                        pactLeftMs=28000;pactTickMs=1000;pactTicks=0;
                        events.repeat(30000);
                    } else events.repeat(5000);
                    break;
                }
                case evSwarmingShadows: {
                    if(passive){events.repeat(5000);break;}
                    auto list=icc2::randomPlayers(*this,1,[&](const LocalRealmPlayer& p){return p.guid!=v&&p.guid!=offtank&&!inPact(p.guid);});
                    if(!list.empty()) {
                        talk(kEmoteSwarmingShadows,list[0]->guid);talk(kSaySwarmingShadows);
                        swarmTarget=list[0]->guid;swarmLeftMs=6000;swarmDropMs=0;
                        events.repeat(30000);
                    } else events.repeat(5000);
                    break;
                }
                case evTwilightBloodbolt: {
                    if(passive){events.repeat(5000);break;}
                    for(auto* p:icc2::randomPlayers(*this,is25ManRaid()?4:2,[&](const LocalRealmPlayer& q){return q.guid!=v&&q.guid!=offtank&&!inPact(q.guid);})) // 4.1871 Is25ManRaid() ? 4 : 2
                        icc::carriedDamage(*this,*p,71818,96,9250,10750);
                    events.repeat(urand(10000,15000));
                    break;
                }
                case evAirPhase:
                    passive=true;setReactState(0);holdChase(true);stopMoving();
                    me().npcWalking=false;movePoint(kPointCenter,kCenter[0],kCenter[1],kCenter[2]);
                    break;
                case evAirStartFlying:movePoint(kPointAir,kAir[0],kAir[1],kAir[2]);break;
                case evWhirlTick:
                    for(auto* p:icc2::randomPlayers(*this,2,[&](const LocalRealmPlayer& q){return std::find(bloodbolted.begin(),bloodbolted.end(),q.guid)==bloodbolted.end();})) {
                        bloodbolted.push_back(p->guid);icc::carriedDamage(*this,*p,71446,96,9250,10750);
                    }
                    if(whirlTicks&&--whirlTicks)events.repeat(2000);
                    break;
                case evAirFlyDown:movePoint(kPointGround,kCenter[0],kCenter[1],kCenter[2]);break;
                default:break;
            }
            if(casting())return;
        }
        if(passive)return;
        doMeleeAttackIfReady();
    }
};

// port 37672 npc_putricide_mutated_abomination Northrend/IcecrownCitadel/boss_professor_putricide.cpp
// port 38285 npc_putricide_mutated_abomination Northrend/IcecrownCitadel/boss_professor_putricide.cpp
/// 4.1900 the Mutated Abomination (VehicleAI; npc_putricide_mutated_abomination and its bar's SpellScripts): summoned by a
/// character's Mutated Transformation at the Drink Me! table and ridden by it (putricideDrinkMe). Its energy starts at 0 of 100 and
/// does not regenerate (70385); the bar (patch_vehicle_catalog.py SCRIPTED_VEHICLE_ABILITIES 21, local_vehicle_scenes.inc) runs
/// useAbility here:
///  * Eat Ooze 70360 / 72527 (spell_putricide_eat_ooze): the nearest Growing Ooze Puddle within 15 yd loses four grow stacks (or
///    goes), the hull gains 4 energy (its ENERGIZE). Refused with no puddle in reach.
///  * Regurgitated Ooze 70539 (45 energy, 37 yd): 6338-6662 nature/shadow on the creature every 2 s for 20 s (its slow is not
///    carried); spell_putricide_regurgitated_ooze: DATA_NAUSEA_ACHIEVEMENT false.
///  * Mutated Slash 70542 (melee): 100 % of the hull's weapon damage on the creature (its armor debuff is not carried).
///  * Unholy Infusion 71516 (100 energy, 25 player bar only; its vehicle spell condition: the driver wears Shadow's Edge 49888):
///    after its 4 s the driver holds Shadow Infusion for 6 min (Putricide's credit reads it).
/// The rider leaving dismisses it. Deviations: its own melee swing, Mutated Transformation's damage aura 70405 and the Mirror Name
/// 72401 are not carried.
struct PortMutatedAbomination : LocalCreatureAI {
    static constexpr uint32_t kEatOoze10=70360,kEatOoze25=72527,kRegurgitatedOoze=70539,kMutatedSlash=70542,kUnholyInfusion=71516;
    struct Dot { uint64_t target; uint32_t leftMs,tickMs; };
    std::vector<Dot> dots;
    uint64_t infusionRider=0;uint32_t infusionMs=0;
    bool boarded=false,started=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);sightAggro=false;}
    void moveInLineOfSight(uint64_t) override {}
    void passengerBoarded(uint64_t who,bool apply) override {
        if(!playerUnit(who))return;
        if(apply){boarded=true;return;}
        despawnOrUnsummon(me()); // RemoveAllPassengers: the vehicle goes
    }
    PortProfessorPutricide* putricide() {
        auto* m=findNearestCreature(icc2::kPutricide,250.f,true);
        return m?dynamic_cast<PortProfessorPutricide*>(g.ensureCreatureAI(*m,players())):nullptr;
    }
    LocalRealmNpc* enemyAt(LocalRealmPlayer& p,uint64_t aimed,float range) {
        auto* m=aimed?creatureUnit(aimed):nullptr;
        if(!m||!g.vehicleScriptEnemy(me(),&p,*m))return nullptr;
        const float reach=range+localCreatureCombatReach(g.content->npc(m->entry));
        return distance2(self->x,self->y,self->z,m->x,m->y,m->z)<=reach*reach?m:nullptr;
    }
    /// The bar's spell `spell` at `aimed`, driven by `p`: 0 used, 1 refused.
    int useAbility(LocalRealmPlayer& p,uint32_t spell,uint64_t aimed) {
        if(me().dead||!me().health)return 1;
        switch(spell) {
            case kEatOoze10:case kEatOoze25: {
                auto* pt=putricide();
                if(!pt||!pt->eatPuddle(me()))return 1;
                me().vehiclePower=std::min<uint32_t>(100u,me().vehiclePower+4u); // ENERGIZE 4 energy
                return 0;
            }
            case kRegurgitatedOoze: {
                auto* m=enemyAt(p,aimed,37.f);if(!m)return 1;
                std::erase_if(dots,[&](const Dot& d){return d.target==m->guid;});
                dots.push_back({m->guid,20000,2000});
                if(auto* pt=putricide()){pt->setInstanceCriteria(12987,12968,false);pt->setInstanceCriteria(12988,12981,false);} // DATA_NAUSEA_ACHIEVEMENT false
                return 0;
            }
            case kMutatedSlash: {
                auto* m=enemyAt(p,aimed,5.f);if(!m)return 1;
                const auto* def=g.content->npc(me().entry);if(!def)return 1;
                g.damageNpcByVehicle(*m,me(),p,g.npcMeleeDamage(me(),g.npcWeaponRoll(me(),*def)),spell,1,players());
                return 0;
            }
            case kUnholyInfusion: // CONDITION_SOURCE_TYPE_VEHICLE_SPELL: the driver wears Shadow's Edge
                if(!PortProfessorPutricide::wearsShadowsEdge(p)||infusionMs)return 1;
                infusionRider=p.guid;infusionMs=4000; // its 4 s cast
                return 0;
            default:return 1;
        }
    }
    void updateAI(uint32_t diff) override {
        if(!started){started=true;me().vehiclePower=0;} // SetPower(POWER_ENERGY, 0)
        if(infusionMs) {
            if(infusionMs>diff)infusionMs-=diff;
            else {
                infusionMs=0;
                auto* r=playerUnit(infusionRider);
                if(r&&r->vehicleGuid==me().guid)if(auto* pt=putricide())pt->shadowInfusion[r->guid]=g.now+360.0; // TARGET_UNIT_MASTER
            }
        }
        for(auto& d:dots) {
            d.leftMs=d.leftMs>diff?d.leftMs-diff:0;
            if(d.tickMs>diff){d.tickMs-=diff;continue;}
            d.tickMs+=2000-diff;
            auto* m=creatureUnit(d.target);auto* r=infusionRider?playerUnit(infusionRider):nullptr;
            if(!r)for(auto* p:players())if(p&&p->vehicleGuid==me().guid){r=p;break;}
            if(icc::alive(m)&&r)g.damageNpcByVehicle(*m,me(),*r,urand(6338,6662),kRegurgitatedOoze,40,players());
        }
        std::erase_if(dots,[](const Dot& d){return !d.leftMs;});
    }
};
/// 4.1900 the Drink Me! table (201584, its goober spell Mutated Transformation 70308; spell_putricide_mutation_init and its
/// aura's removal 5 s later): Putricide alive, not in phase 3 and no abomination of his alive (SPELL_CUSTOM_ERROR_ALL_POTIONS_USED
/// / _TOO_MANY_ABOMINATIONS); then 70311 (71503 when GetSpawnMode() & 1) summons the Mutated Abomination at the character
/// (spell_putricide_mutated_transformation: his zone combat, the ride, his JustSummoned).
struct PutricideTransformation { uint64_t player; uint32_t instanceId,ms; };
std::vector<PutricideTransformation> putricideTransformations;
LocalRealmNpc* putricideOf(uint32_t mapId,uint32_t instanceId) {
    for(auto& m:npcs)if(m.entry==icc2::kPutricide&&m.mapId==mapId&&m.instanceId==instanceId&&!m.npcUnsummoned)return &m;
    return nullptr;
}
bool putricideDrinkMe(LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    if(p.dead||!p.instanceId)return false;
    auto* m=putricideOf(p.mapId,p.instanceId);
    auto* pt=m&&!m->dead?dynamic_cast<PortProfessorPutricide*>(ensureCreatureAI(*m,players)):nullptr;
    if(!pt||pt->phase==3||pt->abominationAlive())return false;
    if(std::any_of(putricideTransformations.begin(),putricideTransformations.end(),[&](const auto& t){return t.player==p.guid;}))return false;
    putricideTransformations.push_back({p.guid,p.instanceId,5000});
    return true;
}
void putricideTransformationsTick(uint32_t diff,const std::vector<LocalRealmPlayer*>& players) {
    if(putricideTransformations.empty())return;
    std::vector<PutricideTransformation> due;
    for(auto& t:putricideTransformations){if(t.ms>diff)t.ms-=diff;else{t.ms=0;due.push_back(t);}}
    std::erase_if(putricideTransformations,[](const auto& t){return !t.ms;});
    for(const auto& t:due) {
        LocalRealmPlayer* p=nullptr;for(auto* q:players)if(q&&q->guid==t.player)p=q;
        if(!p||p->dead||p->instanceId!=t.instanceId)continue;
        auto* m=putricideOf(p->mapId,p->instanceId);
        auto* pt=m&&!m->dead?dynamic_cast<PortProfessorPutricide*>(ensureCreatureAI(*m,players)):nullptr;
        if(!pt||pt->abominationAlive())continue;
        if(!pt->engaged())pt->setInCombatWithZone(); // SetInCombatWithZone
        uint8_t difficulty=0;for(const auto& s:instances)if(s.id==p->instanceId){difficulty=s.difficulty;break;}
        const uint32_t entry=(difficulty&1u)?PortProfessorPutricide::kAbomination25:PortProfessorPutricide::kAbomination10;
        auto* s=npcSummonAt(p->mapId,p->instanceId,p->guid,entry,p->x,p->y,p->z,p->orientation,kLocalSummonManual,0,(difficulty&1u)?71503u:70311u,players,p->guid);
        if(!s)continue;
        const uint64_t hull=s->guid;
        ensureCreatureAI(*s,players);
        if(auto* again=npc(hull))pt->justSummoned(*again);
        if(auto* again=npc(hull);again&&again->vehicleId&&again->vehicleSeatCount&&pendingVehicleBoards.size()<64)
            pendingVehicleBoards.push_back({p->guid,hull}); // VEHICLE_SPELL_RIDE_HARDCODED
    }
}

// port 38501 npc_alchemist_adrianna Northrend/IcecrownCitadel/icecrown_citadel.cpp
/// 4.1673 OnGossipHello: Rotface and Festergut DONE, not already casting, and the character carries both Blight Residues -
/// she casts Harvest Blight Specimen (72155, 3 s; the gossip itself goes on). Its effects at every character in the instance
/// (radius index 28, players only - condition 31 TYPEID_PLAYER): the SCRIPT_EFFECT removes the Orange Residue, the
/// QUEST_COMPLETE of Residue Rendezvous (24873; AreaExploredOrEventHappens, a quest in the log) removes the Green one
/// (spell_icc_harvest_blight_specimen). P15 in the 25-player raid the Spell ctor's GetSpellForDifficultyFromSpell makes it
/// SpellDifficulty.dbc 2138's Harvest Blight Specimen 72162, whose QUEST_COMPLETE is the 25-man Residue Rendezvous 24878.
struct PortAlchemistAdrianna : LocalCreatureAI {
    uint32_t castMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    bool gossipHello(uint64_t player) override {
        if(castMs||bossState(icc2::kBossRotface)!=kLocalBossDone||bossState(icc2::kBossFestergut)!=kLocalBossDone)return false;
        if(g.iccResidue(player,0)&&g.iccResidue(player,1))castMs=3000;
        return false;
    }
    void updateAI(uint32_t diff) override {
        if(!castMs)return;
        if(castMs>diff){castMs-=diff;return;}
        castMs=0;
        const uint32_t kQuest=is25ManRaid()?24878u:24873u; // 72162 : 72155
        for(auto* p:icc::instancePlayers(*this)) {
            auto it=g.iccBlightResidue.find(p->guid);
            if(it!=g.iccBlightResidue.end())it->second[0]=0; // effect 0: Orange Blight Residue removed
            if(localQuestIncomplete(*p,kQuest))g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kQuest,0,1});
            if(it!=g.iccBlightResidue.end())it->second[1]=0; // effect 1: the quest complete, Green Blight Residue removed
        }
    }
};
