// Black Temple and Sunwell Plateau boss ports (AzerothCore 4e80596 scripts). Included by local_creature_ai.inc.

// ---------------------------------------------------------------- 4.1525 Black Temple: Mother Shahraz

// port 22947 boss_mother_shahraz Outland/BlackTemple/boss_mother_shahraz.cpp
/// 4.1525 boss_mother_shahraz (BossAI, DATA_MOTHER_SHAHRAZ). Reset: her frenzy emote once below 10 %. Engaged: her aggro line;
/// Saber Lash Aura (40816) - spell_mother_shahraz_saber_lash_aura's tick every 5 s casts Saber Lash 40810 at her victim
/// (76000 shared among the units hit, SPELL_ATTR0_CU_SHARE_DAMAGE); Random Periodic (40867) - spell_mother_shahraz_random_
/// periodic_aura's 6 s ticks 1, 7, 13, ... apply one of the four beam auras (40862 / 40863 / 40865 / 40866, 30 s), whose
/// spell_mother_shahraz_beam_periodic_aura ticks every 9 s cast its beam (Sinful 40827, Sinister 40859, Vile 40860, Wicked
/// 40861) at a random target; Saber Lash at the victim at 4 s, then every 30 s; a taunt line at 1 min, then every 1-2 min;
/// Silencing Shriek at 30 s, then every 30 s; Enrage with its line after 10 minutes. Slay and death lines.
/// Deviations: the six Prismatic Auras (40880...40897: MOD_DAMAGE_PERCENT_DONE on the characters around her, per school) are
/// refused and not cast; Fatal Attraction (40869: spell_mother_shahraz_fatal_attraction, the teleport of three characters
/// together and 41001's periodic 40871 around each) is refused - neither the spell nor its line (SAY_SPELL) is carried;
/// Saber Lash Immunity (43690, Saber Lash Aura's EFFECT_1 trigger on the targets) is refused; the two auras are the port's
/// timers, not auras in her aura list.
struct PortMotherShahraz : LocalBossAI {
    enum : uint32_t { kSaberLash=40810, kSilencingShriek=40823, kEnrage=45078 };
    enum : uint8_t { kSayTaunt=0, kSayAggro=1, kSaySlay=3, kSayEnrage=4, kSayDeath=5, kEmoteFrenzy=6 };
    static constexpr uint32_t kBeams[4]={40827,40859,40860,40861}; // the trigger spells of 40862 / 40863 / 40865 / 40866
    uint32_t beam=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        scheduleHealthCheck({10},[this]{talk(kEmoteFrenzy);});
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayAggro);
        scheduler.schedule(5000,[this](LocalTaskContext& c){doCastVictim(kSaberLash,true);c.repeat(5000);}) // 40816's 5 s tick
                 .schedule(6000,[this](LocalTaskContext& c){ // 40867's tick 1, 7, 13, ...: a new beam aura of 30 s
                     beam=kBeams[urand(0,3)];
                     for(uint32_t t=9000;t<=27000;t+=9000)
                         scheduler.schedule(t,[this,b=beam](LocalTaskContext&){doCastRandomTarget(b,0,0.f,false,true,true);});
                     c.repeat(36000);})
                 .schedule(4000,[this](LocalTaskContext& c){doCastVictim(kSaberLash);c.repeat(30000);})
                 .schedule(60000,[this](LocalTaskContext& c){talk(kSayTaunt);c.repeat(60000,120000);})
                 .schedule(30000,[this](LocalTaskContext& c){doCastSelf(kSilencingShriek);c.repeat(30000);})
                 .schedule(10u*60000u,[this](LocalTaskContext&){doCastSelf(kEnrage,true);talk(kSayEnrage);});
    }
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);talk(kSayDeath);}
};
