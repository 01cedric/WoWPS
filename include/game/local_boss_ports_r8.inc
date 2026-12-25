// boss ports, round 8: Gruul the Dragonkiller (Gruul's Lair), Garr with his Firesworn (Molten Core).

// ---------------------------------------------------------------- 4.1521 Gruul's Lair: Gruul the Dragonkiller

// port 19044 boss_gruul Outland/GruulsLair/boss_gruul.cpp
/// 4.1521 boss_gruul (BossAI, DATA_GRUUL). Engaged: his line; Growth on himself with its emote at 30.3 s (30.3 s); Cave In
/// at a random character at 29 s, its timer 1.5 s shorter each time while above 4 s; Reverberation at 39.9-55.7 s (repeat);
/// Hurtful Strike at the highest-threat character within 5 yd other than the tank, else the tank, at 5.6 s (8.4 s). Slay and
/// death lines. UpdateAI melees unless rooted (Look Around roots him during Ground Slam).
/// Deviations: Ground Slam (33525, spell_gruul_ground_slam: the tractor beam summons 33495/33514-33520 through 33496) and
/// Shatter (33654 / 33671, spell_gruul_shatter: the stoned players' damage by distance) are refused by the generator - the
/// 35 s (60 s) slam, its line, the 9.7 s DelayAll and the shatter with its line are not run, so Look Around never roots him.
struct PortGruul : LocalBossAI {
    enum : uint32_t { kGrowth=36300, kCaveIn=36240, kReverberation=36297, kHurtfulStrike=33813 };
    enum : uint8_t { kSayAggro=0, kSaySlay=3, kSayDeath=4, kEmoteGrow=5 };
    uint32_t caveInTimer=29000;
    using LocalBossAI::LocalBossAI;
    void reset() override {LocalBossAI::reset();caveInTimer=29000;}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayAggro);
        scheduler.schedule(30300,[this](LocalTaskContext& c){talk(kEmoteGrow);doCastSelf(kGrowth);c.repeat(30300);})
                 .schedule(caveInTimer,[this](LocalTaskContext& c){
                     doCastRandomTarget(kCaveIn);
                     if(caveInTimer>4000)caveInTimer-=1500;
                     c.repeat(caveInTimer);})
                 .schedule(39900,55700,[this](LocalTaskContext& c){doCastSelf(kReverberation);c.repeat(39900+urand(0,15800));})
                 .schedule(5600,[this](LocalTaskContext& c){
                     // SelectTarget(MaxThreat, 0, 5.0f, false, false): the tank left out
                     if(const uint64_t t=selectTarget(Select::MaxThreat,0,5.f,false,false))castSpell(t,kHurtfulStrike);
                     else doCastVictim(kHurtfulStrike);
                     c.repeat(8400);});
    }
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);talk(kSayDeath);}
};

// ---------------------------------------------------------------- 4.1521 Molten Core: Garr and the Firesworn

// port 12057 boss_garr EasternKingdoms/BlackrockMountain/MoltenCore/boss_garr.cpp
/// 4.1521 boss_garr (BossAI, DATA_GARR). Engaged: Separation Anxiety (23487, a server-side PERIODIC_DUMMY of 1 s on the
/// Firesworn within 100 yd: spell_garr_separation_anxiety_aura - one farther than 40 yd from Garr and without it casts
/// Separation Anxiety 23492 on itself); Antimagic Pulse at 15 s (20 s), Magma Shackles at 10 s (15 s). After 10 minutes, and
/// every 20 s after that (processed even while casting): his emote and Firesworn Eruption Trigger (20482) around him - its
/// spell_linked_spell 20482 -> 20483 (SPELL_LINK_HIT) makes every Firesworn hit cast Massive Eruption at itself.
/// Deviations: 23487 and 20482 are server-side spells the generator doesn't carry, so the port runs their effects: the 1 s
/// tick over the Firesworn within 100 yd, and Massive Eruption cast by every living Firesworn within 100 yd (20482's range is
/// not in Spell.dbc). 20482's banish dispel and banish immunity (mechanic 18) are not applied.
struct PortGarr : LocalBossAI {
    enum : uint32_t { kAntimagicPulse=19492, kMagmaShackles=19496, kAnxietyMinion=23492, kMassiveEruption=20483,
                      kFiresworn=12099 };
    uint32_t massEruptionTimer=600000, anxietyTick=1000;
    bool anxiety=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {LocalBossAI::reset();massEruptionTimer=600000;anxiety=false;anxietyTick=1000;}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        anxiety=true;anxietyTick=1000; // DoCastSelf(SPELL_SEPARATION_ANXIETY, true)
        massEruptionTimer=600000;
        scheduler.schedule(15000,[this](LocalTaskContext& c){doCastSelf(kAntimagicPulse);c.repeat(20000);})
                 .schedule(10000,[this](LocalTaskContext& c){doCastSelf(kMagmaShackles);c.repeat(15000);});
    }
    void enterEvadeMode() override {anxiety=false;LocalBossAI::enterEvadeMode();}
    void justDied(uint64_t killer) override {anxiety=false;LocalBossAI::justDied(killer);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(anxiety) { // spell_garr_separation_anxiety_aura::HandlePeriodic, every 1000 ms
            if(anxietyTick<=diff) {
                anxietyTick=1000;
                for(auto* f:creaturesWithEntryInRange(kFiresworn,100.f))
                    if(f&&!f->dead&&distanceTo(f->guid)>40.f&&!unitHasAura(f->guid,kAnxietyMinion))castSpellBy(*f,f->guid,kAnxietyMinion,true);
            } else anxietyTick-=diff;
        }
        if(massEruptionTimer<=diff) { // "This should always process"
            talk(0,me().guid);
            for(auto* f:creaturesWithEntryInRange(kFiresworn,100.f))
                if(f&&!f->dead)castSpellBy(*f,f->guid,kMassiveEruption,true); // 20482 hit -> linked 20483 at itself
            massEruptionTimer=20000;
        } else massEruptionTimer-=diff;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// port 12099 npc_garr_firesworn EasternKingdoms/BlackrockMountain/MoltenCore/boss_garr.cpp
/// 4.1521 npc_garr_firesworn (ScriptedAI): on lethal damage, Eruption at itself unless it killed itself (Massive Eruption),
/// and Frenzy (SERVERSIDE) 19515 around it - its condition hits Garr only, and spell_garr_frenzy makes Garr cast Frenzy 19516
/// at himself. Otherwise melee.
/// Deviation: 19515 is server-side and not carried; the port has Garr within 100 yd cast 19516 at himself directly.
struct PortGarrFiresworn : LocalCreatureAI {
    enum : uint32_t { kEruption=19497, kFrenzy=19516, kGarr=12057 };
    using LocalCreatureAI::LocalCreatureAI;
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(damage<me().health)return;
        if(attacker!=me().guid)doCastSelf(kEruption,true);
        if(auto* garr=findNearestCreature(kGarr,100.f))castSpellBy(*garr,garr->guid,kFrenzy);
    }
};
