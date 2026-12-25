// boss ports: the remaining Northrend five-man dungeon bosses, AzerothCore 4e80596 - Drak'Tharon Keep
// (boss_novos), Ahn'kahet (boss_volazj), Utgarde Pinnacle (boss_svala with npc_ritual_channeler), Azjol-Nerub
// (boss_hadronox with the four crusher-pack scripts, boss_anub_arak), Gundrak (boss_drakkari_colossus with
// boss_drakkari_elemental) and the Pit of Saron (boss_tyrannus). The encounter states and doors are the generated
// instance tables; timings are normal mode (the heroic-only branches are not run).
//
// Spells the generator refuses are carried by the ports, each named where it is (osony::carriedDamage: the spell's school
// and its Spell.dbc base points and die sides), with no aura, stun, knockback, pull or visual of its own.

// ================================================================ Drak'Tharon Keep

// port 26631 boss_novos Northrend/DraktharonKeep/boss_novos.cpp
// Novos the Summoner. Reset: movement disabled, attackable, the achievement ("Oh Novos!") kept. JustEngagedWith: his
// aggro line, Arcane Blast and Arcane Field on himself, unattackable and unselectable (phase 1); from the stairs' channel
// target a Fetid Troll Corpse at 3 s (every 3 s), a Risen Shadowcaster at 9 s (every 10 s) and a Hulking Corpse at 30 s
// (every 30 s); at 16 / 32 / 48 / 64 s his summoning line and emote and a Crystal Handler, alternately at the right and the
// left summon target. At 70 s, and every 2 s after while a crystal still beams at him, phase 2: attackable, the summoning
// stops, Blizzard at a random character at 5-10 s (12-25 s), Wrath of Misery at a random character at 5-10 s (8-16 s), and
// Frostbolt as his spell attack (no melee). A Fetid Troll Corpse that reaches the bottom of the stairs joins the fight and
// fails the achievement. Phase 1 summons other than the handlers stay defensive; handlers and phase 2 summons are in combat
// with the zone. He evades with no character within 80 yd. A slay and a death line.
// Deviations:
//  * The Beam Channel 52106 is the instance's crystals (instance_drak_tharon_keep: a Crystal Handler's death aura 47336 closes
//    its crystal and the crystal's beam ends); it is carried as a count: a crystal beams while fewer than four of his Crystal
//    Handlers have died. Despawn Crystal Handlers 51403 (a script effect making the crystals beam) is not cast.
//  * The summon spells 49103-49105 and 49179 (cast by his channel and summon targets 26712 / 27583) are carried: the creature
//    summoned directly at that target's point; the targets themselves are not summoned.
//  * "Defensive" phase 1 summons are summoned without a target and left to their own scripts.
//  * Arcane Blast 49198 (a knockback with damage, refused) is carried: 1749-1951 arcane at the characters within 15 yd; no
//    knockback. Arcane Field 47346 (a ground aura, refused) is carried: 1665-1935 arcane every second at the characters
//    within 11 yd of him while he is unattackable (its slow is not applied).
//  * Blizzard 49034 (a ground aura, refused) is carried: 1665-1935 frost every 2 s for 6 s at the characters within 8 yd of
//    the target's place.
struct PortNovos : LocalBossAI {
    enum : uint32_t { kArcaneBlastCarried=49198,kArcaneFieldCarried=47346,kBlizzardCarried=49034,kFrostbolt=49037,kWrathOfMisery=50089,
                      kFetidTroll=27598,kHulkingCorpse=27597,kRisenShadowcaster=27600,kCrystalHandler=26627 };
    enum : uint8_t { kSayAggro=0,kSayKill=1,kSayDeath=2,kSaySummoningAdds=3,kSayArcaneField=4,kEmoteSummoningAdds=5 };
    static constexpr float kStairs[3]={-378.40f,-813.13f,59.74f},kRight[3]={-341.31f,-724.40f,28.57f},
                           kLeft[3]={-408.87f,-730.21f,28.58f},kStairsBottom[3]={-373.56f,-770.86f,28.59f};
    bool achievement=true,phase2=false;uint8_t stage=0;uint32_t handlersDied=0;std::set<uint64_t> trollsWalking;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        achievement=true;phase2=false;stage=0;handlersDied=0;trollsWalking.clear();
        setCombatMovement(false);
        setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,false);
    }
    uint32_t getData(uint32_t d) override {return d==entry?uint32_t(achievement):0;}
    void setData(uint32_t d,uint32_t) override {if(d==entry)achievement=false;}
    void moveInLineOfSight(uint64_t) override {}
    LocalRealmNpc* summonAt(uint32_t e,const float* p){return summon(e,p[0],p[1],p[2],0.f,kLocalSummonDead,0);}
    void justEngagedWith(uint64_t who) override {
        talk(kSayAggro);
        LocalBossAI::justEngagedWith(who);
        scheduler.setValidator([]{return true;});
        scheduleTimedEvent(3000,3000,[this]{if(auto* m=summonAt(kFetidTroll,kStairs)){trollsWalking.insert(m->guid);g.npcMovePoint(*m,1,kStairsBottom[0],kStairsBottom[1],kStairsBottom[2]);}},3000,3000);
        scheduleTimedEvent(9000,9000,[this]{summonAt(kRisenShadowcaster,kStairs);},10000,10000);
        scheduleTimedEvent(30000,30000,[this]{summonAt(kHulkingCorpse,kStairs);},30000,30000);
        scheduler.schedule(70000,[this](LocalTaskContext& c){
            if(handlersDied<4){c.repeat(2000);return;}
            scheduler.cancelAll();phase2=true;
            setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,false);
            interruptNonMeleeSpells();
            scheduler.setValidator([this]{return !casting();});
            scheduleTimedEvent(5000,10000,[this]{blizzard();},12000,25000);
            scheduleTimedEvent(5000,10000,[this]{doCastRandomTarget(kWrathOfMisery);},8000,16000);
            if(isHeroic())scheduleTimedEvent(10000,10000,[this]{doCastAOE(59910);},37000,55000); // 4.1707 IsHeroic(): Summon Minions 59910 at 10 s (37-55 s)
        });
        for(const uint32_t t:{16000u,32000u,48000u,64000u})scheduler.schedule(t,[this](LocalTaskContext&){
            talk(kSaySummoningAdds);talk(kEmoteSummoningAdds);
            if(auto* m=summonAt(kCrystalHandler,stage?kLeft:kRight))doZoneInCombat(m);
            stage=stage?0:1;
        });
        removeAllAuras();
        setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,true);
        osony::carriedDamageAround(*this,me().x,me().y,me().z,15.f,kArcaneBlastCarried,64,1749,1951);
        fieldMs=1000;
    }
    uint32_t fieldMs=0;
    void blizzard() {
        const uint64_t t=selectTarget(Select::Random,0,0.f,true);float x,y,z;
        if(!t||!unitPosition(t,x,y,z))return;
        for(uint32_t i=1;i<=3;++i)scheduler.schedule(2000*i,[this,x,y,z](LocalTaskContext&){osony::carriedDamageAround(*this,x,y,z,8.f,kBlizzardCarried,16,1665,1935);});
    }
    void justSummoned(LocalRealmNpc& s) override {
        LocalBossAI::justSummoned(s);
        if(phase2)doZoneInCombat(&s);
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {if(s.entry==kCrystalHandler)++handlersDied;}
    void justDied(uint64_t k) override {talk(kSayDeath);LocalBossAI::justDied(k);}
    void killedUnit(uint64_t) override {talk(kSayKill);}
    void updateAI(uint32_t diff) override {
        for(auto it=trollsWalking.begin();it!=trollsWalking.end();) {
            auto* m=creatureUnit(*it);
            if(!osony::alive(m)){it=trollsWalking.erase(it);continue;}
            if(distance2(m->x,m->y,m->z,kStairsBottom[0],kStairsBottom[1],kStairsBottom[2])<=3.f*3.f){doZoneInCombat(m);achievement=false;it=trollsWalking.erase(it);continue;}
            ++it;
        }
        if(!updateVictim())return;
        if(engaged()&&!selectNearbyPlayer(80.f)){enterEvadeModeOf(me());return;}
        if(!phase2){if(fieldMs<=diff){fieldMs=1000;osony::carriedDamageAround(*this,me().x,me().y,me().z,11.f,kArcaneFieldCarried,64,1665,1935);}else fieldMs-=diff;}
        scheduler.update(diff);events.update(diff);
        if(phase2&&!casting()&&attackReady())doCastVictim(kFrostbolt);
    }
};

// ================================================================ Ahn'kahet

// port 29311 boss_volazj Northrend/AzjolNerub/ahnkahet/boss_herald_volazj.cpp
// Herald Volazj. JustEngagedWith: his aggro line and whisper; Mind Flay on his victim at 8 s (20 s), Shadow Bolt
// Volley at 5 s (5 s), Shiver at a random character at 15 s (15 s). At 66 % and 33 % the timers stop and Insanity: his
// insanity line and whisper, his auras removed, the insanity visual, unselectable and stunned; for each character in combat
// with him (at most five) a Twisted Visage of every other living character, at that character's place, set on the first;
// while visages live he waits, then he is selectable again and the timers restart (with nobody else in the instance
// Insanity ends at once, as in the reference). Death: one of his two death lines and whispers; slay lines with whispers.
// Deviations:
//  * Insanity 57496 (a dummy whose spell script phases each character apart) is the port: there are no phases, so every
//    character sees every visage; Clone Player 57507 (the visage taking the character's look and weapon damage) is not cast.
//  * The whispers (60291-60297, script effects saying a text at the character) are the port saying the whisper text at each
//    character.
//  * Shiver 57949 (a raid proc aura, refused: its proc definition) is not cast.
struct PortVolazj : LocalBossAI {
    enum : uint32_t { kMindFlay=57941,kShadowBoltVolley=57942,kInsanityVisual=57561,kTwistedVisage=30625 };
    enum : uint8_t { kSayAggro=0,kSayInsanity=1,kSaySlay1=2,kSayDeath1=5,kWhisperAggro=7,kWhisperInsanity=8,kWhisperSlay1=9,kWhisperDeath1=12 };
    bool insanity=false;
    using LocalBossAI::LocalBossAI;
    void whisper(uint8_t group){for(auto* p:osony::instancePlayers(*this))talk(group,p->guid);}
    void reset() override {
        LocalBossAI::reset();insanity=false;
        setUnitFlag(kLocalUnitFlagNotSelectable,false);setCombatMovement(true);
        scheduleHealthCheck({66,33},[this]{scheduler.cancelAll();insanityStart();});
    }
    void scheduleTasks() {
        scheduleTimedEvent(8000,8000,[this]{doCastVictim(kMindFlay);},20000,20000);
        scheduleTimedEvent(5000,5000,[this]{doCastVictim(kShadowBoltVolley);},5000,5000);
    }
    void justEngagedWith(uint64_t who) override {LocalBossAI::justEngagedWith(who);talk(kSayAggro);whisper(kWhisperAggro);startTimedAchievement(20382);scheduleTasks();} // 4.1895 Quick Demise timer
    void insanityStart() {
        std::vector<LocalRealmPlayer*> targets;
        for(auto* p:osony::instancePlayers(*this))if(threatOf(p->guid)||creatureEngaged(me()))targets.push_back(p);
        if(targets.empty())return;
        talk(kSayInsanity);whisper(kWhisperInsanity);
        removeAllAuras();doCastSelf(kInsanityVisual,true);
        setUnitFlag(kLocalUnitFlagNotSelectable,true);setCombatMovement(false);stopMoving();
        for(size_t i=0;i<targets.size()&&i<5;++i)
            for(auto* clone:targets)if(clone!=targets[i]&&!clone->dead)
                if(auto* v=summon(kTwistedVisage,clone->x,clone->y,clone->z,clone->orientation,kLocalSummonCorpse,0))attackStart(*v,targets[i]->guid);
        insanity=true;
    }
    void justDied(uint64_t k) override {
        LocalBossAI::justDied(k);
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
        const uint8_t r=uint8_t(urand(0,1));talk(kSayDeath1+r);whisper(kWhisperDeath1+r);
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v)){const uint8_t r=uint8_t(urand(0,2));talk(kSaySlay1+r);whisper(kWhisperSlay1+r);}}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        if(insanity) {
            if(summonsHaveEntry(kTwistedVisage)&&std::any_of(summons.begin(),summons.end(),[this](uint64_t id){auto* m=creatureUnit(id);return osony::alive(m)&&m->entry==kTwistedVisage;}))return;
            insanity=false;
            setUnitFlag(kLocalUnitFlagNotSelectable,false);setCombatMovement(true);
            removeAurasDueToSpell(kInsanityVisual);
            scheduleTasks();
        }
        doMeleeAttackIfReady();
    }
};

// ================================================================ Utgarde Pinnacle

// port 29281 boss_svala Northrend/UtgardeKeep/UtgardePinnacle/boss_svala.cpp
// Svala (29281, becoming Svala Sorrowgrave 26668). Until her event she is immune to all. SetData(1, 1) (the
// SmartTrigger of areatrigger 5140) starts it once: the Lich King's image (29280) summoned for 59 s, 5 s later her first
// line; 8 s later his line; 9 s later he casts Arthas Transforming Svala at her and she Svala Transforming; 3 s later she
// lifts; 9 s later Svala Transforming (the transform) and her new entry, Sorrowgrave; 2 s later her line; 12 s later his;
// 9 s later her last intro line facing north; 13 s later she drops and 2 s later she is attackable with her sword and
// attacks a character within 100 yd. JustEngagedWith: in combat with the zone, her aggro line; Sinister Strike on her
// victim at 3 s (3-5 s); Call Flames at 11 s (8-12 s) - a Ball of Flame from a random brazier (not the last one) 0.5 /
// 2.5 / 4.5 s later; the ritual at 25 s: at a random character her sacrifice line, three Ritual Channelers (27281) set on
// the character (each casting Paralyze at it), the character teleported onto the altar, she near-teleported above it and
// rooted, Ritual Strike; 25 s later (her other events delayed as long) she comes down, chases her victim again and the
// channelers are despawned. Death: the summons despawned, her line. A slay line.
// Deviations:
//  * Ball of Flame 48246 (cast by a Flame Brazier 27273 with one target) is carried: 1913-2587 fire at one random character
//    within 100 yd of her.
//  * Ritual Strike 48331 (trigger missiles of 48277 / 59930) is carried: 48277's 6650-7350 shadow at the sacrificed
//    character, then its 1000 shadow every second until the ritual ends; the damage to the channelers (its dummy) is not
//    dealt.
//  * Hover heights and the hover packet are not shown; the mirror object's state is not changed; the image's channel is not
//    interrupted at the transform (it ends with its 3 s duration).
//  * The Dragonflayer Spectators' SetData(1, 2) at the transform is not sent.
//  * Arthas Transforming Svala 54142, Svala Transforming 54140 / 54205 and Call Flames 48258 (visual auras, a transform
//    script and a send-event, refused) are not cast; the transform is her entry update alone.
//  * Paralyze 48278 (the channelers' area stun, refused) is not cast: the sacrificed character is not stunned.
struct PortSvala : LocalBossAI {
    enum : uint32_t { kArthasTransforming=54142,kSvalaTransforming2=54140,kSvalaTransforming1=54205,kSinisterStrike=15667,
                      kCallFlames=48258,kParalyze=48278,kBallOfFlameCarried=48246,kRitualStrikeCarried=48277,
                      kRitualChanneler=27281,kArthas=29280,kFlameBrazier=27273,kSorrowgrave=26668 };
    enum : uint8_t { kTalkIntroS1=0,kTalkIntroS2=0,kTalkIntroS3=1,kSayAggro=2,kSaySlay=3,kSayDeath=4,kSaySacrifice=5,
                     kTalkIntroA1=0,kTalkIntroA2=1 };
    enum : uint32_t { evSS=1,evFlames,evFlames2,evRitual,evRitualEnd };
    bool started=false,ritual=false;uint64_t arthas=0,lastBrazier=0,sacrificed=0;uint32_t ritualTickMs=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        lastBrazier=0;ritual=false;sacrificed=0;
        setInstanceCriteria(7322,0,false); // 4.1895 Reset: DATA_SVALA_ACHIEVEMENT false
        setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,!started);
        setCombatMovement(true);
    }
    void enterEvadeMode() override {setCombatMovement(true);LocalBossAI::enterEvadeMode();}
    void setData(uint32_t d,uint32_t v) override {
        if(d!=1||v!=1||started)return;
        started=true;
        setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
        if(auto* a=summon(kArthas,295.81f,-366.16f,92.57f,1.58f,kLocalSummonTimedOrCorpse,59000))arthas=a->guid;
        scheduler.schedule(5000,[this](LocalTaskContext&){talk(kTalkIntroS1);
        scheduler.schedule(8000,[this](LocalTaskContext&){if(auto* a=creatureUnit(arthas))talkBy(*a,kTalkIntroA1);
        scheduler.schedule(9000,[this](LocalTaskContext&){
        scheduler.schedule(3000,[this](LocalTaskContext&){
        scheduler.schedule(9000,[this](LocalTaskContext&){
            updateEntry(kSorrowgrave);
            setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
            removeAllAuras();
        scheduler.schedule(2000,[this](LocalTaskContext&){talk(kTalkIntroS2);
        scheduler.schedule(12000,[this](LocalTaskContext&){if(auto* a=creatureUnit(arthas))talkBy(*a,kTalkIntroA2);
        scheduler.schedule(9000,[this](LocalTaskContext&){setFacing(float(M_PI)/2.f);talk(kTalkIntroS3);
        scheduler.schedule(15000,[this](LocalTaskContext&){
            setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
            if(const uint64_t t=selectNearbyPlayer(100.f))attackStart(me(),t);
        });});});});});});});});});
    }
    void justEngagedWith(uint64_t) override {
        setInCombatWithZone();talk(kSayAggro);
        events.schedule(evSS,3000);events.schedule(evFlames,11000);events.schedule(evRitual,25000);
    }
    void justDied(uint64_t k) override {despawnSummons();talk(kSayDeath);LocalBossAI::justDied(k);}
    void killedUnit(uint64_t v) override {
        if(playerUnit(v))talk(kSaySlay);
        // a Scourge Hulk killed by her: DATA_SVALA_ACHIEVEMENT true (The Incredible Hulk) and its kill credit for the instance.
        if(const auto* c=creatureUnit(v);c&&c->entry==26555){setInstanceCriteria(7322,0,true);doUpdateAchievementCriteria(0,26555,1);}
    }
    void ballOfFlame() {
        std::vector<LocalRealmNpc*> braziers=creaturesWithEntryInRange(kFlameBrazier,100.f),pick;
        for(auto* b:braziers)if(b->guid!=lastBrazier)pick.push_back(b);
        if(pick.empty())pick=braziers;
        if(!pick.empty())lastBrazier=pick[urand(0,uint32_t(pick.size()-1))]->guid;
        if(const uint64_t t=selectTarget(Select::Random,0,100.f,true))if(auto* p=playerUnit(t))osony::carriedDamage(*this,*p,kBallOfFlameCarried,4,1913,2587);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evSS:doCastVictim(kSinisterStrike);events.repeat(urand(3000,5000));break;
            case evFlames:
                for(const auto s:std::vector<uint64_t>(summons))if(auto* m=creatureUnit(s);m&&m->entry==kRitualChanneler)despawnOrUnsummon(*m);
                events.schedule(evFlames2,500);events.schedule(evFlames2,2500);events.schedule(evFlames2,4500);
                events.repeat(urand(8000,12000));
                break;
            case evFlames2:ballOfFlame();break;
            case evRitual:
                if(const uint64_t t=selectTarget(Select::Random,0,0.f,true)) {
                    talk(kSaySacrifice);
                    static constexpr float kLoc[3][3]={{296.42f,-355.01f,90.94f},{302.36f,-352.01f,90.54f},{291.39f,-350.89f,90.54f}};
                    for(const auto& l:kLoc)if(auto* c=summon(kRitualChanneler,l[0],l[1],l[2],0.f,kLocalSummonTimedOrCorpse,360000)){addThreatBy(*c,t);}
                    if(auto* p=playerUnit(t))g.zaAqTeleportPlayer(*p,296.632f,-346.075f,90.63f,4.6f);
                    nearTeleportTo(296.632f,-346.075f,110.f,4.6f);
                    setCombatMovement(false);stopMoving();
                    sacrificed=t;ritual=true;ritualTickMs=1000;
                    if(auto* p=playerUnit(t))osony::carriedDamage(*this,*p,kRitualStrikeCarried,32,6650,7350);
                }
                events.delayEvents(25001);
                events.schedule(evRitualEnd,25000);
                break;
            case evRitualEnd:
                ritual=false;sacrificed=0;
                setCombatMovement(true);moveChase();
                despawnSummons();
                break;
            default:break;
        }
    }
    void addThreatBy(LocalRealmNpc& c,uint64_t t){attackStart(c,t);}
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        if(!updateVictim())return;
        if(ritual&&sacrificed) {
            if(ritualTickMs<=diff){ritualTickMs=1000;if(auto* p=playerUnit(sacrificed);p&&!p->dead){const uint32_t d=dungeonMode(1000u,2000u);osony::carriedDamage(*this,*p,kRitualStrikeCarried,32,d,d);}} // 4.1707 spell_svala_ritual_strike_aura: IsHeroic() ? 2000 : 1000
            else ritualTickMs-=diff;
        }
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute())executeEvent(id);
        if(!ritual)doMeleeAttackIfReady();
    }
};

// port 27281 npc_ritual_channeler Northrend/UtgardeKeep/UtgardePinnacle/boss_svala.cpp
// npc_ritual_channelerAI (a NullCreatureAI): it never attacks or moves on its own; Svala's port sets its target and
// has it cast Paralyze (its AttackStart). 4.1707: in heroic Shadows in the Dark 59407 on itself at its reset (AttackStart's, which runs at once).
struct PortRitualChanneler : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {if(isHeroic()&&!unitHasAura(guid,59407u))addAura(59407u,guid);} // 4.1707 GetDifficulty() == DUNGEON_DIFFICULTY_HEROIC
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t) override {}
};

// ================================================================ Azjol-Nerub

// port 28921 boss_hadronox Northrend/AzjolNerub/AzjolNerub/boss_hadronox.cpp
// Hadronox. Reset: crusher pack 1 (summon group 1) in place. A pack-1 crusher engaged by a character (its
// ACTION_CRUSHER_ENGAGED): the encounter in progress, packs 2 and 3 summoned and walking down, and his climb - at once, at
// 45 s and at 70 s (the last only once the crushers are dead) his emote, passive, a point move to the next step; at the last
// step his Web Front Doors. JustEngagedWith: Pierce Armor on his victim at 1 s (8 s), Acid Cloud at a random character at
// 10 s (25 s), Leech Poison at 4 s (12 s), Web Grab at 15 s (25 s). Below 70 % damage not from characters is scaled down
// (none below 5 %). A unit dying under his Leech Poison heals him 10 %. Every second: with no character on his threat list he
// evades, with one he is aggressive again. GetData (Hadronox Denied): the front doors not webbed.
// Deviations:
//  * The world triggers' periodic summons (53035-53037, the champions, necromancers and crypt fiends crawling down from the
//    upper tunnels while the doors are not webbed) are not carried.
//  * Web Grab 53406 (a pull with damage, refused) is carried: 2357-2643 physical at the characters within 60 yd; no pull.
//    Web Front Doors 53177 is the flag only.
//  * Leech Poison 53030 (a leech aura with a spell script, refused) is carried: 500 nature every second for 10 s at the
//    characters within 25 yd, no heal per tick; a character dying in those 10 s is the KilledUnit heal (10 %); its own
//    heal at death (53800) is not cast.
//  * Acid Cloud 53400 (a ground aura, refused) is carried: 707-793 nature every second for 90 s at the characters within
//    5 yd of the target's place.
struct PortHadronox : LocalBossAI {
    enum : uint32_t { kPierceArmor=53418,kAcidCloudCarried=53400,kLeechPoisonCarried=53030,kWebGrabCarried=53406,
                      kCrusher=28922,kChampion=29117,kCryptFiend=29118,kNecromancer=29119 };
    enum : uint8_t { kSayEmote=0 };
    enum : uint32_t { evMove1=1,evMove2,evMove3,evAcid,evLeech,evPierce,evGrab,evCheckEvade };
    static constexpr float kSteps[3][3]={{562.191f,514.068f,696.507f},{615.802f,517.418f,695.681f},{530.420f,560.003f,733.225f}};
    uint32_t crushersLeft=0;bool doorsWebbed=false,lastPlayerCombat=false,started=false;std::set<uint64_t> leeched;
    using LocalBossAI::LocalBossAI;
    void reset() override {LocalBossAI::reset();started=false;doorsWebbed=false;lastPlayerCombat=false;summonPack(1);}
    void summonPack(uint32_t group) {
        struct Row { uint32_t group,entry;float x,y,z,o;uint32_t ms; };
        static constexpr Row kRows[]={
            {1,kCrusher,529.691f,547.126f,731.916f,4.79965f,45000},{1,kChampion,539.208f,549.754f,732.867f,4.55531f,30000},{1,kCryptFiend,520.391f,548.789f,732.012f,5.0091f,30000},
            {2,kCrusher,493.477f,603.344f,760.563f,5.44024f,45000},{2,kChampion,490.442f,604.335f,763.182f,5.6256f,30000},{2,kNecromancer,488.825f,609.282f,767.588f,5.59029f,30000},
            {3,kCrusher,566.979f,602.571f,759.642f,3.88597f,45000},{3,kCryptFiend,569.348f,604.999f,763.214f,4.17983f,30000},{3,kNecromancer,572.474f,607.411f,767.178f,3.94417f,30000}};
        crushersLeft=0;
        for(const auto& r:kRows)if(r.group==group)if(auto* m=summon(r.entry,r.x,r.y,r.z,r.o,kLocalSummonCorpseTimed,r.ms)) {
            ++crushersLeft;setDataOn(*m,1,group);doActionOf(*m,3);
        }
    }
    void doAction(int32_t a) override {
        if(a==2){if(crushersLeft)--crushersLeft;}
        else if(a==1) {
            if(started)return;started=true;
            if(instanceBoss())setBossState(instanceBoss()->bossId,kLocalBossInProgress);
            events.schedule(evCheckEvade,5000);
            summonPack(2);summonPack(3);
            events.schedule(evMove1,0);events.schedule(evMove2,45000);events.schedule(evMove3,70000);
        }
    }
    void killedUnit(uint64_t v) override {
        if(me().dead||!leeched.count(v))return;
        me().health=std::min(me().maxHealth,me().health+me().maxHealth/10);
    }
    void justEngagedWith(uint64_t) override {
        events.reschedule(evAcid,10000);events.reschedule(evLeech,4000);events.reschedule(evPierce,1000);
        events.reschedule(evGrab,15000);events.reschedule(evCheckEvade,1000);
    }
    bool inCombatWithPlayer() {for(const auto& e:me().threat)if(playerUnit(e.guid))return true;return false;}
    void damageTaken(uint64_t who,uint32_t& damage) override {
        if(!playerUnit(who)&&healthBelowPct(70)) {
            if(healthBelowPctDamaged(5,damage))damage=0;
            else damage=uint32_t(float(damage)*(100.f*float(me().health)/float(std::max<uint32_t>(1,me().maxHealth))-5.f)/65.f);
        }
        LocalBossAI::damageTaken(who,damage);
    }
    void move(uint32_t id) {
        talk(kSayEmote);setReactState(0);stopMoving();
        movePoint(id,kSteps[id-1][0],kSteps[id-1][1],kSteps[id-1][2]);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evPierce:doCastVictim(kPierceArmor);events.repeat(8000);break;
            case evAcid:
                if(const uint64_t t=selectTarget(Select::Random,0,100.f,false)){float x,y,z;if(unitPosition(t,x,y,z))
                    for(uint32_t i=1;i<=90;++i)scheduler.schedule(1000*i,[this,x,y,z](LocalTaskContext&){osony::carriedDamageAround(*this,x,y,z,5.f,kAcidCloudCarried,8,707,793);});}
                events.repeat(25000);
                break;
            case evLeech:
                for(uint32_t i=1;i<=10;++i)scheduler.schedule(1000*i,[this,i](LocalTaskContext&){
                    leeched.clear();
                    if(i<10)for(auto* p:osony::instancePlayers(*this))if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=25.f*25.f){leeched.insert(p->guid);osony::carriedDamage(*this,*p,kLeechPoisonCarried,8,500,500);}
                });
                events.repeat(12000);
                break;
            case evGrab:osony::carriedDamageAround(*this,me().x,me().y,me().z,60.f,kWebGrabCarried,1,2357,2643);events.repeat(25000);break;
            case evMove3:if(crushersLeft>0){events.repeat(2000);break;}move(3);break;
            case evMove1:case evMove2:move(id);break;
            case evCheckEvade:
                if(inCombatWithPlayer()!=lastPlayerCombat) {
                    lastPlayerCombat=!lastPlayerCombat;
                    if(lastPlayerCombat)setReactState(2);
                    else{enterEvadeModeOf(me());return;}
                }
                events.repeat(1000);
                break;
            default:break;
        }
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        setReactState(2);
        if(id==evMove3)doorsWebbed=true;
    }
    uint32_t getData(uint32_t d) override {return d==entry?(doorsWebbed?0u:1u):0u;}
    void updateAI(uint32_t diff) override {
        events.update(diff);
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute())executeEvent(id);
        doMeleeAttackIfReady();
    }
};

// port 28922 npc_anub_ar_crusher Northrend/AzjolNerub/AzjolNerub/boss_hadronox.cpp
// port 29117 npc_anub_ar_crusher_champion Northrend/AzjolNerub/AzjolNerub/boss_hadronox.cpp
// port 29118 npc_anub_ar_crusher_crypt_fiend Northrend/AzjolNerub/AzjolNerub/boss_hadronox.cpp
// port 29119 npc_anub_ar_crusher_necromancer Northrend/AzjolNerub/AzjolNerub/boss_hadronox.cpp
// npc_hadronox_crusherPackAI and its four scripts: SetData(1, pack) - pack 0 aggressive, a pack passive;
// ACTION_PACK_WALK - a point move to its entry's place for the pack, then it faces that place's orientation. A passive pack
// member engaging (or seeing a character in its attack range) sets every pack member of its pack within 40 yd aggressive on
// the same target. Crusher: Smash at 8-12 s (13-21 s); in pack 1 Hadronox's ACTION_CRUSHER_ENGAGED and its aggro line; at
// 25 % its emote and Frenzy; its death Hadronox's ACTION_CRUSHER_DIED. Champion: Rend at 4-8 s (12-16 s), Pummel at
// 15-19 s (12-17 s). Crypt Fiend: Crushing Webs at 4-8 s (12-16 s), Infected Wound at 15-19 s (16-25 s). Necromancer:
// Shadow Bolt at 2-4 s (2-5 s), Animate Bones (either rank) at 37-45 s (35-50 s).
// Deviations:
//  * Smash 53318 (damage with a knockback, refused) is carried: 5550-6450 physical at the victim; no knockback.
//  * Animate Bones 53334 / 53336 (a periodic trigger of a skeleton summon, refused) is not cast.
struct PortHadronoxPack : LocalCreatureAI {
    enum : uint32_t { kSmash=53318,kFrenzy=53801,kRend=59343,kPummel=59344,kCrushingWebs=59347,kInfectedWound=59348,
                      kShadowBolt=53333,kAnimateBones1=53334,kAnimateBones2=53336,kHadronox=28921,
                      kCrusher=28922,kChampion=29117,kCryptFiend=29118,kNecromancer=29119 };
    enum : uint8_t { kSayCrusherAggro=1,kSayCrusherEmote=2 };
    enum : uint32_t { evA=1,evB };
    uint32_t pack=0;bool facing=false,hadFrenzy=false;
    using LocalCreatureAI::LocalCreatureAI;
    const float* place(uint32_t p) const {
        static constexpr float kCr[3][4]={{529.6913f,547.1257f,731.9155f,4.799650f},{517.51f,561.439f,734.0306f,4.520403f},{543.414f,551.728f,732.0522f,3.996804f}};
        static constexpr float kCh[3][4]={{539.2076f,549.7539f,732.8668f,4.55531f},{527.3098f,559.5197f,732.9407f,4.742493f},{0,0,0,0}};
        static constexpr float kCf[3][4]={{520.3911f,548.7895f,732.0118f,5.0091f},{0,0,0,0},{550.9611f,545.1674f,731.9031f,3.996804f}};
        static constexpr float kNe[3][4]={{0,0,0,0},{507.6937f,563.3471f,734.8986f,4.520403f},{535.1049f,552.8961f,732.8441f,3.996804f}};
        if(p<1||p>3)return nullptr;
        const float* r=entry==kCrusher?kCr[p-1]:entry==kChampion?kCh[p-1]:entry==kCryptFiend?kCf[p-1]:kNe[p-1];
        return r[0]==0.f?nullptr:r;
    }
    void reset() override {events.reset();hadFrenzy=false;}
    void setData(uint32_t d,uint32_t v) override {if(d==1){pack=v;setReactState(pack?0:2);}}
    uint32_t getData(uint32_t d) override {return d==1?pack:0;}
    void doAction(int32_t a) override {if(a==3)if(const float* p=place(pack))movePoint(3,p[0],p[1],p[2]);}
    void movementInform(uint32_t type,uint32_t id) override {if(type==kLocalMotionPoint&&id==3)facing=true;}
    void justEngagedWith(uint64_t who) override {
        if(pack)for(const uint32_t e:{kCrusher,kChampion,kNecromancer,kCryptFiend})for(auto* m:creaturesWithEntryInRange(e,40.f))
            if(m!=self)if(auto* ai=g.ensureCreatureAI(*m,players());ai&&ai->getData(1)==pack){ai->setReactState(2);attackStart(*m,who);}
        switch(entry) {
            case kCrusher:
                events.schedule(evA,urand(8000,12000));
                if(pack==1)if(auto* h=findNearestCreature(kHadronox,300.f))if(auto* ai=g.ensureCreatureAI(*h,players());ai&&ai->entry==kHadronox&&ai->bossState(ai->instanceBoss()?ai->instanceBoss()->bossId:0)!=kLocalBossInProgress){ai->doAction(1);talk(kSayCrusherAggro);}
                break;
            case kChampion:case kCryptFiend:events.schedule(evA,urand(4000,8000));events.schedule(evB,urand(15000,19000));break;
            case kNecromancer:events.schedule(evA,urand(2000,4000));events.schedule(evB,urand(37000,45000));break;
            default:break;
        }
    }
    void moveInLineOfSight(uint64_t who) override {
        if(!pack||creatureEngaged(me()))return;
        if(playerUnit(who)&&withinDist(who,10.f))attackStart(me(),who);
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(entry!=kCrusher||hadFrenzy||!healthBelowPctDamaged(25,damage))return;
        hadFrenzy=true;talk(kSayCrusherEmote);doCastSelf(kFrenzy);
    }
    void justDied(uint64_t) override {
        if(entry==kCrusher)if(auto* h=findNearestCreature(kHadronox,300.f))if(auto* ai=g.ensureCreatureAI(*h,players());ai&&ai->entry==kHadronox)ai->doAction(2);
    }
    void updateAI(uint32_t diff) override {
        if(facing){facing=false;if(const float* p=place(pack))setFacing(p[3]);}
        if(!updateVictim())return;
        events.update(diff);
        while(const uint32_t id=events.execute()) {
            switch(entry) {
                case kCrusher:if(auto* p=playerUnit(victim()))osony::carriedDamage(*this,*p,kSmash,1,5550,6450);events.schedule(evA,urand(13000,21000));break;
                case kChampion:if(id==evA){doCastVictim(kRend);events.schedule(evA,urand(12000,16000));}else{doCastVictim(kPummel);events.schedule(evB,urand(12000,17000));}break;
                case kCryptFiend:if(id==evA){doCastVictim(kCrushingWebs);events.schedule(evA,urand(12000,16000));}else{doCastVictim(kInfectedWound);events.schedule(evB,urand(16000,25000));}break;
                case kNecromancer:if(id==evA){doCastVictim(kShadowBolt);events.schedule(evA,urand(2000,5000));}else{events.schedule(evB,urand(35000,50000));}break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 29120 boss_anub_arak Northrend/AzjolNerub/AzjolNerub/boss_anubarak.cpp
// Anub'arak. His intro line the first time he sees a character. JustEngagedWith: his aggro line; Carrion Beetles at
// 6.5 s (25 s), Leeching Swarm at 20 s (20 s, his locust line), Pound at 15 s (18 s: at a random character within 10 yd,
// rooted 3.3 s); the doors close 5 s later (the encounter in progress). At 75 / 50 / 25 % the emerged timers stop, his
// submerge line, Submerge: unattackable and unselectable, his Leeching Swarm gone, and the submerged phase - emerge at 60 s
// or 5 s after the last large summon (Guardian / Venomancer) dies; at 75 % a Guardian at 4 s and Assassin pairs at 4 / 24 /
// 44 s; at 50 % and 25 % also a Venomancer at 24 s, and at 25 % Darters at 4 / 12 / 26 / 32 / 45 s. Emerge: attackable,
// Emerge, the emerged timers. Submerged he cannot die. A slay and a death line.
// Deviations:
//  * The summon spells 53599 / 53610 / 53614 / 53615 (cast by his summon-group world triggers) are carried: the add summoned
//    directly at the guardian trigger's point (summon group 1) or at a random balcony point (summon group 2); the triggers
//    are not summoned.
//  * Carrion Beetles 53520 (a periodic dummy summoning two beetles 29209 every second for 4 s, refused) is carried: the
//    beetles summoned beside him.
//  * Impale 53456 (his periodic impale while submerged; its force-cast summons the impale target, refused) is not cast.
//  * Pound 53472 (its spell script casts Pound damage 53509) is carried: 9425-10575 physical at the target 3.3 s later.
//  * Clear All Debuffs 34098, Submerge 53421 and Emerge 53500 (script and visual spells, refused) are not cast: submerging
//    is his unattackable state alone.
//  * Leeching Swarm 53467 (periodic 53468: a percent leech of the targets' health, refused) is carried: 330-370 nature every
//    second for 20 s at the characters within 60 yd.
struct PortAnubArak : LocalBossAI {
    enum : uint32_t { kLeechingSwarmCarried=53468,kPoundCarried=53509,kSelfRoot=42716,kClearAllDebuffs=34098,kSubmerge=53421,
                      kEmerge=53500,kBeetle=29209,kDarter=29213,kAssassin=29214,kGuardian=29216,kVenomancer=29217 };
    enum : uint8_t { kSayAggro=0,kSaySlay=1,kSayDeath=2,kSayLocust=3,kSaySubmerge=4,kSayIntro=5 };
    enum : uint32_t { evBeetles=1,evSwarm,evPound,evEnableRotate,evCloseDoors,evEmerge,evGuardian,evVenomancer,evDarter,evAssassins };
    static constexpr float kGuardianPos[4]={549.622f,352.047f,240.89f,3.45575f};
    static constexpr float kBalcony[8][4]={{478.739f,252.85f,250.544f,0.0523599f},{621.319f,268.482f,250.544f,3.33358f},{622.904f,252.945f,250.544f,3.12414f},
        {478.149f,269.009f,250.544f,6.12611f},{478.547f,297.045f,250.544f,5.79449f},{478.291f,224.827f,250.235f,0.401426f},{620.622f,298.263f,250.544f,3.7001f},{620.704f,224.562f,250.232f,2.53073f}};
    bool intro=false,submerged=false;uint8_t phase=0;uint32_t largeLeft=0,swarmMs=0,swarmLeftMs=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,false);
        largeLeft=0;phase=0;submerged=false;swarmLeftMs=0;
        scheduleHealthCheck({75,50,25},[this]{
            cancelEmerged();talk(kSaySubmerge);
            submerged=true;setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,true);swarmLeftMs=0;
            ++phase;scheduleSubmerged();
        });
    }
    void cancelEmerged(){for(const uint32_t e:{evBeetles,evSwarm,evPound,evEnableRotate})events.cancel(e);}
    void cancelSubmerged(){for(const uint32_t e:{evEmerge,evGuardian,evVenomancer,evDarter,evAssassins})events.cancel(e);}
    void scheduleEmerged(){cancelSubmerged();events.schedule(evBeetles,6500);events.schedule(evSwarm,20000);events.schedule(evPound,15000);}
    void scheduleSubmerged() {
        cancelEmerged();
        events.schedule(evEmerge,60000);
        events.schedule(evGuardian,4000);
        if(isHeroic())events.schedule(evGuardian,7000); // 4.1707 IsHeroic(): a second Guardian at 7 s
        for(const uint32_t t:{4000u,24000u,44000u})events.schedule(evAssassins,t);
        largeLeft=isHeroic()?2:1; // 4.1707 _remainingLargeSummonsBeforeEmerge = IsHeroic() ? 2 : 1
        if(phase>=2) {
            events.schedule(evVenomancer,24000);
            if(isHeroic())events.schedule(evVenomancer,29000); // 4.1707 IsHeroic(): a second Venomancer at 29 s
            largeLeft=isHeroic()?4:2; // 4.1707 IsHeroic() ? 4 : 2
        }
        if(phase==3)for(const uint32_t t:{4000u,12000u,26000u,32000u,45000u})events.schedule(evDarter,t);
    }
    void justEngagedWith(uint64_t) override {talk(kSayAggro);startTimedAchievement(20381);scheduleEmerged();events.schedule(evCloseDoors,5000);} // 4.1895 Gotta Go! timer
    void moveInLineOfSight(uint64_t who) override {if(!intro&&playerUnit(who)){intro=true;talk(kSayIntro);}}
    void justDied(uint64_t k) override {talk(kSayDeath);LocalBossAI::justDied(k);}
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        if(!submerged)return;
        if((s.entry==kGuardian||s.entry==kVenomancer)&&largeLeft&&--largeLeft==0)events.reschedule(evEmerge,5000);
    }
    void damageTaken(uint64_t a,uint32_t& damage) override {
        LocalBossAI::damageTaken(a,damage);
        if(submerged&&damage>=me().health)damage=me().health?me().health-1:0;
    }
    void summonAdd(uint32_t e,const float* p){if(auto* m=summon(e,p[0],p[1],p[2],p[3],kLocalSummonCorpseTimed,30000))doZoneInCombat(m);}
    const float* balcony(){return kBalcony[urand(0,7)];}
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evCloseDoors:_justEngagedWith();break;
            case evBeetles:
                for(uint32_t i=0;i<4;++i)scheduler.schedule(1000*i,[this](LocalTaskContext&){for(int k=0;k<2;++k){
                    const float a=float(urand(0,628))/100.f;
                    if(auto* b=summon(kBeetle,me().x+std::cos(a)*5.f,me().y+std::sin(a)*5.f,me().z,a,kLocalSummonCorpseTimed,30000))doZoneInCombat(b);}});
                events.schedule(evBeetles,25000);
                break;
            case evSwarm:talk(kSayLocust);swarmLeftMs=20000;swarmMs=1000;events.schedule(evSwarm,20000);break;
            case evPound:
                if(const uint64_t t=selectTarget(Select::Random,0,10.f)) {
                    doCastSelf(kSelfRoot,true);setCombatMovement(false);
                    events.schedule(evEnableRotate,3300);
                    scheduler.schedule(3300,[this,t](LocalTaskContext&){if(auto* p=playerUnit(t))osony::carriedDamage(*this,*p,kPoundCarried,1,9425,10575);});
                }
                events.schedule(evPound,18000);
                break;
            case evEnableRotate:removeAurasDueToSpell(kSelfRoot);setCombatMovement(true);break;
            case evEmerge:
                submerged=false;
                setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,false);
                scheduleEmerged();
                break;
            case evGuardian:summonAdd(kGuardian,kGuardianPos);break;
            case evVenomancer:summonAdd(kVenomancer,kGuardianPos);break;
            case evDarter:summonAdd(kDarter,balcony());break;
            case evAssassins:summonAdd(kAssassin,balcony());summonAdd(kAssassin,balcony());break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        if(swarmLeftMs) {
            swarmLeftMs=swarmLeftMs>diff?swarmLeftMs-diff:0;
            if(swarmMs<=diff){swarmMs=1000;osony::carriedDamageAround(*this,me().x,me().y,me().z,60.f,kLeechingSwarmCarried,8,330,370);}
            else swarmMs-=diff;
        }
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute())executeEvent(id);
        if(!submerged)doMeleeAttackIfReady();
    }
};

// ================================================================ Gundrak

// port 29307 boss_drakkari_colossus Northrend/Gundrak/boss_drakkari_colossus.cpp
// Drakkari Colossus. Reset (not evading): frozen (Freeze Anim), unattackable, five Living Mojos (29830) summoned at
// the altar; invincible (never below 1 health). A summoned mojo engaged by a character (its ACTION_INFORM): in combat with
// the zone, the mojos charge to the altar's middle and vanish 1.2 s later, 3.5 s later the fight - the freeze gone,
// attackable, Mighty Blow on his victim at 10 s (10 s), Mortal Strikes on himself at 7 s (7 s). At 51 % and 2 % Emerge and
// a Drakkari Elemental (29573, passive for 3 s), unselectable and standing; at 2 % the elemental starts at half health and
// does not merge. The elemental merging back (despawned): half health, selectable, the freeze gone, the chase again. The
// elemental's death kills him.
// Deviations:
//  * Emerge Summon 54851 (a summon in front of him) is carried: the elemental summoned 3 yd in front of him.
//  * Emerge 54850 (a dummy, refused) is not cast. Mortal Strikes 54715 (a proc aura, refused) is carried: its Mortal Strikes
//    debuff 54716 cast at his victim every 7 s instead of on his hits.
//  * The mojos' ACTION_INFORM is his port watching his summoned mojos for combat (the mojo port leaves summoned ones idle);
//    ACTION_MERGE is the point move and the despawn done by him.
struct PortDrakkariColossus : LocalBossAI {
    enum : uint32_t { kFreezeAnim=52656,kMightyBlow=54719,kMortalStrike=54716,kLivingMojo=29830,kElemental=29573 };
    enum : uint32_t { evStart=1,evMightyBlow,evMortalStrike };
    static constexpr float kMojo[5][3]={{1663.1f,743.6f,143.1f},{1669.97f,753.7f,143.1f},{1680.7f,750.7f,143.1f},{1680.7f,737.1f,143.1f},{1670.4f,733.5f,143.1f}};
    bool secondEmerge=false,informed=false,frozen=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        doCastSelf(kFreezeAnim,true);frozen=true;
        setUnitFlag(kLocalUnitFlagNonAttackable,true);setUnitFlag(kLocalUnitFlagNotSelectable,false);
        for(const auto& p:kMojo)summon(kLivingMojo,p[0],p[1],p[2],0.f,kLocalSummonManual,0);
        secondEmerge=false;informed=false;invincible=true;
    }
    void justReachedHome() override {doCastSelf(kFreezeAnim,true);frozen=true;}
    void inform() {
        if(informed)return;informed=true;
        setInCombatWithZone();
        for(const auto id:std::vector<uint64_t>(summons))if(auto* m=creatureUnit(id);osony::alive(m)&&m->entry==kLivingMojo) {
            g.npcMovePoint(*m,1,1672.96f,743.488f,143.338f);
            creatureTimedEventOf(*m,1200);
        }
        events.schedule(evStart,3500);
        events.schedule(evMightyBlow,10000+3500);events.schedule(evMortalStrike,7000+3500);
        scheduleHealthCheck({51},[this]{emerge();});
        scheduleHealthCheck({2},[this]{secondEmerge=true;emerge();});
    }
    void creatureTimedEventOf(LocalRealmNpc& m,uint32_t ms){g.creatureTimedEvent(m.guid,ms,[](Impl& gg,LocalRealmNpc& c,const std::vector<LocalRealmPlayer*>& pl){if(!c.npcDespawned&&!c.npcUnsummoned)gg.npcForceDespawn(c,pl);});}
    void emerge() {
        const float x=me().x+std::cos(me().orientation)*3.f,y=me().y+std::sin(me().orientation)*3.f;
        if(auto* e=summon(kElemental,x,y,me().z,me().orientation,kLocalSummonCorpse,0)) {
            if(secondEmerge){e->health=e->maxHealth/2;if(auto* ai=g.ensureCreatureAI(*e,players()))ai->doAction(2);}
        }
        setUnitFlag(kLocalUnitFlagNotSelectable,true);stopMoving();
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {if(s.entry==kElemental)g.npcKillSelf(*self,players());}
    void summonedCreatureDespawn(LocalRealmNpc& s) override {
        LocalBossAI::summonedCreatureDespawn(s);
        if(s.entry!=kElemental||s.dead)return;
        me().health=me().maxHealth/2;
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
        removeAurasDueToSpell(kFreezeAnim);frozen=false;
        moveChase();
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evStart:removeAurasDueToSpell(kFreezeAnim);frozen=false;setUnitFlag(kLocalUnitFlagNonAttackable,false);break;
            case evMightyBlow:doCastVictim(kMightyBlow);events.schedule(evMightyBlow,10000);break;
            case evMortalStrike:doCastVictim(kMortalStrike);events.schedule(evMortalStrike,7000);break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        if(!informed)for(const auto id:summons)if(auto* m=creatureUnit(id);osony::alive(m)&&m->entry==kLivingMojo&&creatureEngaged(*m))
            for(const auto& e:m->threat)if(playerUnit(e.guid)){inform();break;}
        if(!updateVictim())return;
        if(g.npcUnitFlags(me())&kLocalUnitFlagNotSelectable)return;
        events.update(diff);
        while(const uint32_t id=events.execute())executeEvent(id);
        if(!frozen)doMeleeAttackIfReady();
    }
};

// port 29573 boss_drakkari_elemental Northrend/Gundrak/boss_drakkari_colossus.cpp
// Drakkari Elemental. Its spawn effect at reset; from its summoning a health check every second, Surge at 7 s (15 s)
// and Mojo Volley at once. The health check: below 56 % Face Me, the surge visual, Merge and gone 2 s later (the colossus
// takes over); ACTION_INFORM (the second emerge) cancels it. Surge: its line, the surge visual, at a random character within
// 40 yd. Death: its altar emote.
// Deviations:
//  * Surge 54801 (a dummy charge, refused) is carried: it is near-teleported beside the target and Drenched in Mojo 54819's
//    2138-2362 nature at the characters within 5 yd.
//  * Mojo Volley 54849 (a periodic trigger of 54847 every 2 s, refused) is carried: 1750-2250 nature at the characters
//    within 99 yd every 2 s.
//  * Elemental Spawn Effect 54888 (refused) is not cast.
//  * Face Me 54991 and Merge 54878 (a charge back to the colossus) are not cast.
struct PortDrakkariElemental : LocalCreatureAI {
    enum : uint32_t { kSurgeVisual=54827,kSurgeDamageCarried=54819,kMojoVolleyCarried=54847 };
    enum : uint8_t { kSaySurge=0,kEmoteAltar=1 };
    enum : uint32_t { evHealth=1,evSurge,evVolley };
    uint32_t volleyMs=0;bool volley=false;
    LocalCreatureAI* init(){events.schedule(evHealth,1000);events.schedule(evSurge,7000);events.schedule(evVolley,0);return this;}
    PortDrakkariElemental(Impl& o,const LocalRealmNpc& n):LocalCreatureAI(o,n){init();}
    void doAction(int32_t a) override {if(a==2)events.cancel(evHealth);}
    void justDied(uint64_t) override {talk(kEmoteAltar);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(volley){if(volleyMs<=diff){volleyMs=2000;osony::carriedDamageAround(*this,me().x,me().y,me().z,99.f,kMojoVolleyCarried,8,1750,2250);}else volleyMs-=diff;}
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evHealth:
                if(healthBelowPct(56)){doCastSelf(kSurgeVisual,true);events.reset();volley=false;
                    g.creatureTimedEvent(guid,2000,[](Impl& gg,LocalRealmNpc& c,const std::vector<LocalRealmPlayer*>& pl){if(!c.dead&&!c.npcDespawned&&!c.npcUnsummoned)gg.npcForceDespawn(c,pl);});break;}
                events.schedule(evHealth,1000);
                break;
            case evSurge:
                talk(kSaySurge);doCastSelf(kSurgeVisual,true);
                if(const uint64_t t=selectTarget(Select::Random,0,40.f,true))if(auto* p=playerUnit(t)) {
                    nearTeleportTo(p->x,p->y,p->z,me().orientation);
                    osony::carriedDamageAround(*this,p->x,p->y,p->z,5.f,kSurgeDamageCarried,8,2138,2362);
                }
                events.schedule(evSurge,15000);
                break;
            case evVolley:volley=true;volleyMs=2000;break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// ================================================================ Pit of Saron

// port 36658 boss_tyrannus Northrend/FrozenHalls/PitOfSaron/boss_scourgelord_tyrannus.cpp
// Scourgelord Tyrannus. Passive and unattackable on Rimefang (36661, his vehicle) until DoAction(1): Rimefang
// leaves (its ride removed), he jumps to the exit and makes it his home, his auras removed, attackable, in combat with the
// zone, Full Heal, his aggro line; Forceful Smash on his victim at 14-16 s (in melee range, else 3 s later; 1 s later Unholy
// Power with his dark might line and emote, the smash again 40-48 s later), Overlord's Brand at a random character within
// 95 yd at 4-6 s (11-12 s), Rimefang's Icy Blast at a random character at 5 s (5 s), the mark at 25 s (25 s: his mark line,
// his emote at the character, Rimefang's Hoarfrost at it, the Icy Blast pushed to 10 s). His victim farther than 100 yd
// from the arena's check point or 20 yd above or below it: full health and evade (Rimefang despawned, he despawned). Death:
// his line, the encounter done. A slay line.
// Deviations:
//  * 4.1899 DoAction(1) is the general's tunnel event (PortPosGeneralSecond, summoned by at_tyrannus_event_starter once the
//    progress is AFTER_TUNNEL_WARN). Since no script at the pin counts the ambush kills (see PortTyrannusEvents) that progress
//    is not reached there; while the progress is below it and no general stands, the first character within 60 yd of the
//    exit still starts the fight 15 s later (the port's stand-in).
//  * Rimefang's flight path (PATH_BEGIN_VALUE + 18) is not run; it stays at its place. The jump is a near teleport.
//  * Overlord's Brand 69172 (a dummy aura with a spell script copying the branded character's damage and healing to his
//    victim and to himself, 69189 / 69190, refused) is not cast; the event keeps its timing.
//  * Full Heal 43979 (refused) is his health set to full. 4.1899 Unholy Power 69167 (refused) is carried as its +75 % damage
//    done for 10 s (a creature buff; no size or speed change).
//  * Forceful Smash 69155 (damage with a knockback, refused) is carried: 28275-31725 physical at his victim; no knockback
//    or dazed aura.
//  * Icy Blast 69232 and Hoarfrost 69246 (trigger missiles, refused) are carried: 69233's / 69245's 4813-6187 frost at the
//    characters within 7 / 8 yd of the target. 4.1899 Hoarfrost after its 5 s cast, with its 5 s stun (the player hold) on
//    those it hits; Icy Blast leaves its zone (69238: 60 s, every 2 s 2313-2687 frost within 7 yd; its slow is not applied).
struct PortTyrannus : LocalBossAI {
    enum : uint32_t { kForcefulSmashCarried=69155,
                      kIcyBlastCarried=69233,kHoarfrostCarried=69245,kRimefang=36661 };
    enum : uint8_t { kSayIntro2=1,kSayAggro=2,kSaySlay=3,kSayDeath=4,kSayMark=5,kEmoteMark=6,kSayDarkMight=7,kEmoteDarkMight=8 };
    enum : uint32_t { evSmash=1,evUnholy,evBrand,evIcyBlast,evMark };
    static constexpr float kExit[4]={1023.46f,159.12f,628.2f,5.23f},kCheck[3]={1009.29f,163.15f,628.157f};
    bool introHeard=false,fighting=false;
    struct Zone { float x,y,z; uint32_t leftMs,tickMs; };
    std::vector<Zone> zones; uint64_t hoarTarget=0; uint32_t hoarMs=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        events.reset();fighting=false;zones.clear();hoarMs=0;
        setUnitFlag(kLocalUnitFlagNonAttackable,true);setReactState(0);
        if(me().instanceId)setBossState(PitOfSaronInstance::kDataTyrannus,kLocalBossNotStarted); // 4.1899 SetData(DATA_TYRANNUS, NOT_STARTED)
    }
    LocalRealmNpc* rimefang(){return findNearestCreature(kRimefang,250.f);}
    void moveInLineOfSight(uint64_t who) override {
        if(introHeard||fighting)return;
        if(me().instanceId&&(g.pitOfSaronProgress(me().instanceId)>=5||g.instanceCreature(PitOfSaronInstance::kMap,me().instanceId,37581)||
           g.instanceCreature(PitOfSaronInstance::kMap,me().instanceId,37580)))return; // 4.1899 the general's event runs it
        auto* p=playerUnit(who);if(!p||distance2(p->x,p->y,p->z,kExit[0],kExit[1],kExit[2])>60.f*60.f)return;
        introHeard=true;
        scheduler.schedule(15000,[this](LocalTaskContext&){doAction(1);});
    }
    void doAction(int32_t a) override {
        if(a!=1||fighting)return;
        fighting=true;
        nearTeleportTo(kExit[0],kExit[1],kExit[2],kExit[3]);setHomeHere();
        removeAllAuras();
        setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc,false);setReactState(2);
        doZoneInCombat();
        me().health=me().maxHealth;
        talk(kSayAggro);
        events.reset();
        events.schedule(evSmash,urand(14000,16000));events.schedule(evBrand,urand(4000,6000));
        events.schedule(evIcyBlast,5000);events.schedule(evMark,25000);
    }
    void enterEvadeMode() override {
        // the general's DoAction(1) and despawn (DATA_MARTIN_OR_GORKUN_GUID)
        if(me().instanceId)for(const uint32_t e:{37581u,37580u})if(auto* gn=g.instanceCreature(PitOfSaronInstance::kMap,me().instanceId,e)){doActionOf(*gn,1);despawnOrUnsummon(*gn);}
        zones.clear();hoarMs=0;
        if(auto* r=rimefang())despawnOrUnsummon(*r);
        fighting=false;introHeard=false;
        LocalBossAI::enterEvadeMode();
    }
    void justDied(uint64_t k) override {
        talk(kSayDeath);LocalBossAI::justDied(k);
        if(me().instanceId)for(const uint32_t e:{37581u,37580u})if(auto* gn=g.instanceCreature(PitOfSaronInstance::kMap,me().instanceId,e))doActionOf(*gn,2); // 4.1899
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSaySlay);}
    void frostAt(uint64_t t,uint32_t spell,float radius) {
        float x,y,z;if(!unitPosition(t,x,y,z))return;
        osony::carriedDamageAround(*this,x,y,z,radius,spell,16,4813,6187);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evSmash:
                if(withinMeleeRange(victim())){if(auto* p=playerUnit(victim()))osony::carriedDamage(*this,*p,kForcefulSmashCarried,1,28275,31725);events.schedule(evUnholy,1000);break;}
                events.repeat(3000);
                break;
            case evUnholy: {
                talk(kSayDarkMight);talk(kEmoteDarkMight);events.schedule(evSmash,urand(40000,48000));
                LocalNpcBuff b;b.spellId=69167;b.remainingMs=b.durationMs=10000;b.casterGuid=me().guid;b.damagePct=75;b.damagePctSchool=127; // 4.1899
                me().npcBuffs.push_back(b);
                break;
            }
            case evBrand:events.repeat(urand(11000,12000));break;
            case evIcyBlast:
                if(const uint64_t t=selectTarget(Select::Random,0,190.f,true))if(rimefang()) {
                    frostAt(t,kIcyBlastCarried,7.f);
                    float x,y,z;if(unitPosition(t,x,y,z))zones.push_back({x,y,z,60000,2000}); // 4.1899 Icy Blast 69238's zone
                }
                events.repeat(5000);
                break;
            case evMark:
                if(const uint64_t t=selectTarget(Select::Random,0,190.f,true))if(rimefang()){talk(kSayMark);talk(kEmoteMark,t);hoarTarget=t;hoarMs=5000;} // 4.1899 the 5 s cast
                events.repeat(25000);events.reschedule(evIcyBlast,10000);
                break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        if(!updateVictim())return;
        float x,y,z;
        if(unitPosition(victim(),x,y,z)&&(distance2(x,y,z,kCheck[0],kCheck[1],kCheck[2])>100.f*100.f||z>kCheck[2]+20.f||z<kCheck[2]-20.f)) {
            me().health=me().maxHealth;enterEvadeModeOf(me());return;
        }
        events.update(diff);
        for(auto& zn:zones) { // 4.1899
            zn.leftMs=zn.leftMs>diff?zn.leftMs-diff:0;
            if(zn.tickMs>diff){zn.tickMs-=diff;continue;}
            zn.tickMs=2000;
            osony::carriedDamageAround(*this,zn.x,zn.y,zn.z,7.f,69238,16,2313,2687);
        }
        std::erase_if(zones,[](const Zone& zn){return !zn.leftMs;});
        if(hoarMs){
            if(hoarMs>diff)hoarMs-=diff;
            else {
                hoarMs=0;float x,y,z;
                if(unitPosition(hoarTarget,x,y,z)) {
                    osony::carriedDamageAround(*this,x,y,z,8.f,kHoarfrostCarried,16,4813,6187);
                    for(auto* p:players())if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&distance2(p->x,p->y,p->z,x,y,z)<=64.f)
                        holdPlayer(*p,kHoarfrostCarried,5000);
                }
            }
        }
        if(casting())return;
        while(const uint32_t id=events.execute())executeEvent(id);
        doMeleeAttackIfReady();
    }
};
