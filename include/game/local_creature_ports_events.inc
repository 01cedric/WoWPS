// the world events' creature ports (included right after local_creature_ports_vehicles.inc; makeCreatureAI dispatches them).

// port 23686 npc_soh_fire_trigger Events/hallows_end.cpp
// the Headless Horseman Flame Bunny of the Shade of the Horseman's village fires. Start Fire (42132, the Shade's)
// lights it with Fire (42074, PERIODIC_DUMMY every 3 s; spell_hallows_end_base_fire: the creature caster's GetData(0) % 3
// is 0 for the bunny itself, so 1.5 times as long) at amount 2 when the Shade's player count % 3 > 0, else 1; Spread Fire
// (42079, from a burning neighbour) at amount 0. Each tick raises the amount up to 3 (from then on only every third
// tick acts) and at 3 casts Spread Fire at the nearest bunny within 7 yd that does not burn. Water Splash (42348, a
// Water Bucket's landing) takes 2 off a fire above 2 (the tick count restarts), else puts it out. The fire's model scale
// is not kept; the Fire aura stays on the bunny as the visible marker the buckets aim at.
struct PortSohFireTrigger : LocalCreatureAI {
    enum : uint32_t { kFire=42074, kStartFire=42132, kSpreadFire=42079, kWaterSplash=42348, kFireTrigger=23686, kShade=23543, kAmplitudeMs=4500 };
    bool burning=false;int32_t amount=0;uint32_t tickMs=0,ticks=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {extinguish();}
    void justEngagedWith(uint64_t) override {}
    uint32_t getData(uint32_t) override {return burning?1u:0u;} // Unit::HasPeriodicDummyAura
    void setAura(bool on) {
        g.npcEraseBuffs(me(),[](const LocalNpcBuff& b){return b.spellId==kFire;});
        if(on&&me().npcBuffs.size()<kLocalMaxNpcBuffs){LocalNpcBuff b;b.spellId=kFire;b.casterGuid=guid;b.indefinite=true;me().npcBuffs.push_back(b);}
    }
    void extinguish(){burning=false;amount=0;tickMs=0;ticks=0;setAura(false);}
    void light(int32_t value){burning=true;amount=value;tickMs=kAmplitudeMs;ticks=0;setAura(true);}
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(spell==kStartFire) {
            uint32_t playerCount=0;
            if(auto* shade=creatureUnit(caster);shade&&shade->entry==kShade)if(auto* ai=g.bindAI(*shade,players()))playerCount=ai->getData(0);
            light(playerCount%3>0?2:1);
        } else if(spell==kSpreadFire) {
            light(0); // the spreading bunny's own GetData(0) is 0: amount 0
        } else if(spell==kWaterSplash&&burning) {
            if(amount>2){amount-=2;ticks=0;tickMs=kAmplitudeMs;} // AuraEffect::ResetPeriodic(true)
            else extinguish();
        }
    }
    void updateAI(uint32_t diff) override {
        if(!burning)return;
        if(tickMs>diff){tickMs-=diff;return;}
        tickMs=kAmplitudeMs;++ticks;
        if(amount<3)++amount;
        else if(ticks%3!=2)return;
        if(amount>=3) {
            LocalRealmNpc* best=nullptr;float bestD=7.f*7.f;
            for(auto* m:creaturesWithEntryInRange(kFireTrigger,7.f)) {
                if(m==self||m->dead)continue;
                if(auto* ai=g.bindAI(*m,players());ai&&ai->getData(0))continue; // the spell's condition: no Fire on the target
                const float d=distance2(self->x,self->y,self->z,m->x,m->y,m->z);if(d<=bestD){bestD=d;best=m;}
            }
            if(best)g.creatureAISpellHit(*best,guid,kSpreadFire,players());
        }
    }
};

// port 24519 23973 npc_costumed_orphan_matron Events/hallows_end.cpp
// The Costumed / Masked Orphan Matron: accepting "Let the Fires Come!" (12135 / 12139) while no fire event runs
// summons the Shade of the Horseman (23543, corpse-timed 10 s) at its village's start point with its flight path; the
// quests are offered for 400 s after (allowQuest). The quest menu's filter (Let the Fires Come only without an event,
// Stop the Fires only during one) is not kept: both stay offered.
// port 23973 npc_costumed_orphan_matron Events/hallows_end.cpp
// port 24519 npc_costumed_orphan_matron Events/hallows_end.cpp
struct PortCostumedOrphanMatron : LocalCreatureAI {
    enum : uint32_t { kShade=23543, kEventMs=400000 };
    struct Village { float x,y,z,o; uint32_t path; };
    static constexpr Village kVillages[]={
        {-9494.4f,48.53f,70.5f,0.5f,235431},       // Goldshire
        {-5558.34f,-499.46f,414.12f,2.08f,235432}, // Kharanos
        {-4163.58f,-12460.30f,63.02f,4.31f,235433},// Azure Watch
        {373.2f,-4723.4f,31.2f,3.2f,235434},       // Razor Hill
        {2195.2f,264.0f,55.62f,0.15f,235435},      // Brill
        {9547.91f,-6809.9f,27.96f,3.4f,235436}};   // Falconwing Square
    uint32_t eventMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {eventMs=0;}
    void justEngagedWith(uint64_t) override {}
    void questAccept(uint64_t,uint32_t quest) override {
        if((quest!=12135&&quest!=12139)||eventMs)return;
        // GetInitXYZ by the matron's area: the village start point nearest to her.
        const Village* at=nullptr;float bestD=0;
        for(const auto& v:kVillages){const float d=distance2(self->x,self->y,self->z,v.x,v.y,v.z);if(!at||d<bestD){at=&v;bestD=d;}}
        if(!at||bestD>300.f*300.f)return;
        eventMs=1;
        if(auto* shade=summon(kShade,at->x,at->y,at->z,at->o,kLocalSummonCorpseTimed,10000)) {
            const uint64_t shadeGuid=shade->guid;
            if(auto* ai=g.bindAI(*shade,players()))ai->doAction(int32_t(at->path));
            if(auto* again=creatureUnit(shadeGuid))g.npcPatrolStart(*again,at->path,true,0);
        }
    }
    void updateAI(uint32_t diff) override {
        if(!eventMs)return;
        eventMs+=diff;if(eventMs>=kEventMs)eventMs=0;
    }
};

// port 23543 npc_hallows_end_soh Events/hallows_end.cpp
// The Shade of the Horseman (Stop the Fires! 11131 / 11219, "Let the Fires Come!" 12135 / 12139): passive and not
// attackable on its flight path, it takes the Flame Bunnies within 100 yd, speaks at 3 s, lights fires at 25 s and 43 s
// (CastFires: the players within 60 yd decide how many) and from 63 s every 15 s checks them: none burning ends the
// event in the villagers' favour - the Shade lands at its village's point, becomes attackable and attacks the nearest
// player within 30 yd; after the 21st check any fire still burning fails it (the fires go out, the Shade leaves).
// In combat Conflagration (42380) at a random target within 30 yd every 12 s from 6 s (with its talk) and Cleave
// (42587) every 8 s from 7 s. Its death speaks and completes the four quests for every character within 100 yd
// (AreaExploredOrEventHappens). The mount aura (48025), the walk speed 3, the flight flags, the Conflagration's sound
// cast (48149) are presentation, not kept. 4.1821: the Summon Lantern (44255) at the landing point places the Large
// Jack-o'-Lantern (186887), the quest giver of Smash the Pumpkin - it was wrongly taken for presentation.
struct PortHallowsEndSoh : LocalCreatureAI {
    enum : uint32_t { kFireTrigger=23686, kStartFire=42132, kConflagration=42380, kCleave=42587, kLandPoint=8, kLargeJackOLantern=186887 };
    std::vector<uint64_t> fires;uint32_t path=0,playerCount=0,counter=0;
    uint32_t prepareMs=0,fire1Ms=0,fire2Ms=0,checkMs=0,attackMs=0,conflagMs=0,cleaveMs=0;bool fighting=false;
    using LocalCreatureAI::LocalCreatureAI;
    void doAction(int32_t param) override {path=uint32_t(param);}
    uint32_t getData(uint32_t) override {return playerCount;}
    void reset() override {
        playerCount=0;counter=0;fighting=false;
        fires.clear();for(auto* m:creaturesWithEntryInRange(kFireTrigger,100.f))fires.push_back(m->guid);
        prepareMs=3000;fire1Ms=25000;fire2Ms=43000;checkMs=63000;attackMs=0;
        setReactState(0);setUnitFlag(kLocalUnitFlagNonAttackable,true);
    }
    void enterEvadeMode() override {despawnOrUnsummon(me());}
    void moveInLineOfSight(uint64_t) override {}
    void justEngagedWith(uint64_t) override {conflagMs=6000;cleaveMs=7000;}
    bool burning(uint64_t fire) {
        auto* m=creatureUnit(fire);if(!m)return false;
        auto* ai=g.bindAI(*m,players());return ai&&ai->getData(0);
    }
    bool anyBurning(){for(const auto f:fires)if(burning(f))return true;return false;}
    void landPoint(float& x,float& y,float& z) {
        switch(path) {
            case 235431:x=-9445.1f;y=63.27f;z=58.16f;break;
            case 235432:x=-5616.30f;y=-481.89f;z=398.99f;break;
            case 235433:x=-4198.1f;y=-12509.13f;z=46.6f;break;
            case 235434:x=360.9f;y=-4735.5f;z=11.773f;break;
            case 235435:x=2229.4f;y=263.1f;z=36.13f;break;
            case 235436:x=9532.9f;y=-6833.8f;z=18.5f;break;
            default:x=self->x;y=self->y;z=self->z;break;
        }
    }
    void castFires(bool initial) {
        std::vector<uint64_t> idle;
        for(const auto f:fires)if(creatureUnit(f)&&!burning(f))idle.push_back(f);
        if(idle.empty())return;
        uint32_t near=0;
        for(auto* p:players())if(p&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&distance2(p->x,p->y,p->z,self->x,self->y,self->z)<=60.f*60.f)++near;
        if(!near)return;
        playerCount=near-1;
        if(!initial) {
            const float playerRate=std::max(0.f,0.5f-float(playerCount)*0.25f);
            if(float(idle.size())<float(fires.size())*playerRate)return; // more fires burn than the players hold back
        } else ++playerCount;
        uint32_t sizeCount=playerCount/3+1;
        if(initial&&playerCount>0)sizeCount+=playerCount%2;
        std::shuffle(idle.begin(),idle.end(),g.meleeRandom); // Acore::Containers::RandomResize
        if(idle.size()>sizeCount)idle.resize(sizeCount);
        for(const auto f:idle)if(auto* m=creatureUnit(f))g.creatureAISpellHit(*m,guid,kStartFire,players());
    }
    void finishEvent(bool failed) {
        checkMs=0;
        if(failed) {
            talk(4);
            for(const auto f:fires)if(auto* m=creatureUnit(f))if(auto* ai=g.bindAI(*m,players()))if(auto* fire=dynamic_cast<PortSohFireTrigger*>(ai))fire->extinguish();
            despawnOrUnsummon(me());
            return;
        }
        talk(5);
        float x,y,z;landPoint(x,y,z);
        g.npcMoveIdle(me());movePoint(kLandPoint,x,y,z);
    }
    void movementInform(uint32_t type,uint32_t point) override {
        if(type==kLocalMotionPoint&&point==kLandPoint)attackMs=2000;
    }
    bool due(uint32_t& timer,uint32_t diff){if(!timer)return false;if(timer>diff){timer-=diff;return false;}timer=0;return true;}
    void updateAI(uint32_t diff) override {
        if(due(prepareMs,diff))talk(1);
        if(due(fire1Ms,diff))castFires(true);
        if(due(fire2Ms,diff))castFires(true);
        if(due(checkMs,diff)) {
            if(!anyBurning()){finishEvent(false);return;}
            if(++counter>21){finishEvent(anyBurning());return;}
            if(counter==5)talk(2);
            else if(counter==15)talk(3);
            castFires(false);
            checkMs=15000;
        }
        if(due(attackMs,diff)) {
            setUnitFlag(kLocalUnitFlagNonAttackable,false);setReactState(2);fighting=true;
            uint64_t nearest=0;float bestD=30.f*30.f;
            for(auto* p:players())if(p&&!p->dead&&p->mapId==self->mapId&&p->instanceId==self->instanceId) {
                const float d=distance2(p->x,p->y,p->z,self->x,self->y,self->z);if(d<=bestD){bestD=d;nearest=p->guid;}
            }
            if(nearest)attackStart(me(),nearest);
        }
        if(!updateVictim())return;
        if(due(conflagMs,diff)) {
            if(const uint64_t target=selectTarget(Select::Random,0,30.f,true)){castSpell(target,kConflagration);talk(0,target);}
            conflagMs=12000;
        }
        if(due(cleaveMs,diff)){doCastVictim(kCleave,true);cleaveMs=8000;}
        doMeleeAttackIfReady();
    }
    void justDied(uint64_t) override {
        talk(6);
        // GetPosToLand + CastSpell(x, y, z, SPELL_SUMMON_LANTERN): Summon Lantern 44255's missile lands at the
        // village's point and 44231 places the Large Jack-o'-Lantern (186887, SUMMON_OBJECT_WILD, 300 s, the caster's
        // facing) - the quest-giver object of Smash the Pumpkin (12133 / 12155). The missile's flight is not kept.
        {float x,y,z;landPoint(x,y,z);summonGameObject(kLargeJackOLantern,x,y,z,self->orientation,300000);}
        for(auto* p:players())if(p&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&distance2(p->x,p->y,p->z,self->x,self->y,self->z)<=100.f*100.f)
            for(const uint32_t quest:{11219u,11131u,12139u,12135u})
                g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|(quest&~(kLocalPendingQuestEvent|kLocalPendingQuestFail)),0,1});
    }
};

// port 26917 npc_alexstraza_the_lifebinder Events/childrens_week.cpp
// The Dragon Queen (13954 Oracle orphan / 13955 Wolvar orphan): a character within 10 yd (2D) whose quest is
// incomplete and whose orphan is out starts the scene; every 5 s the orphan walks 5 yd in front of Alexstrasza and
// speaks (the Wolvar's with Krasus, 27990, within 10 yd), she speaks and kneels, and at the end the character's
// GroupEventHappens and the orphan follows it again. A missing orphan or character resets the scene. Her stand
// states, the facings and her gossip's Key to the Focusing Iris casts (60989 / 60992) are not kept.
struct PortAlexstraszaLifebinder : LocalCreatureAI {
    enum : uint32_t { kOracleOrphan=33533, kWolvarOrphan=33532, kKrasus=27990, kQuestOracle=13954, kQuestWolvar=13955 };
    uint32_t timer=0;uint8_t phase=0;uint64_t playerGuid=0,orphanGuid=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {timer=0;phase=0;playerGuid=orphanGuid=0;}
    void justEngagedWith(uint64_t) override {}
    LocalRealmNpc* orphanOf(const LocalRealmPlayer& p,uint32_t orphan) {
        for(auto& m:g.npcs)if(m.entry==orphan&&m.npcSummoner==p.guid&&!m.dead&&!m.npcUnsummoned&&!m.npcDespawned)return &m;
        return nullptr;
    }
    void moveInLineOfSight(uint64_t who) override {
        if(phase)return;
        auto* p=playerUnit(who);if(!p)return;
        const float dx=p->x-self->x,dy=p->y-self->y;if(dx*dx+dy*dy>=10.f*10.f)return;
        if(localQuestIncomplete(*p,kQuestOracle)){if(auto* o=orphanOf(*p,kOracleOrphan)){playerGuid=p->guid;orphanGuid=o->guid;phase=1;}}
        else if(localQuestIncomplete(*p,kQuestWolvar)){if(auto* o=orphanOf(*p,kWolvarOrphan)){playerGuid=p->guid;orphanGuid=o->guid;phase=7;}}
    }
    void updateAI(uint32_t diff) override {
        if(!phase)return;
        if(timer>diff){timer-=diff;return;}
        auto* p=playerUnit(playerGuid);auto* o=creatureUnit(orphanGuid);
        if(!p||!o||o->dead||o->npcUnsummoned||o->npcDespawned){reset();return;}
        const auto front=[&]{g.npcMovePoint(*o,0,self->x+std::cos(self->orientation)*5.f,self->y+std::sin(self->orientation)*5.f,self->z);};
        const auto finish=[&](uint32_t quest){groupEventHappens(p->guid,quest);moveFollowBy(*o,p->guid,1.f,1.5707964f);reset();};
        timer=5000;
        switch(phase) {
            case 1:front();talkBy(*o,11);break;
            case 2:talkBy(*o,12);break;
            case 3:talkBy(*o,13);break;
            case 4:talk(2);break;
            case 5:talkBy(*o,14);break;
            case 6:finish(kQuestOracle);return;
            case 7:front();talkBy(*o,11);break;
            case 8:if(auto* krasus=findNearestCreature(kKrasus,10.f))talkBy(*krasus,8);break;
            case 9:talkBy(*o,12);break;
            case 10:talk(2);break;
            case 11:talkBy(*o,13);break;
            case 12:finish(kQuestWolvar);return;
            default:reset();return;
        }
        ++phase;
    }
};

// ---------------------------------------------------------------- 4.1562 the Headless Horseman (Events/hallows_end.cpp)

// port 23775 boss_headless_horseman_head Events/hallows_end.cpp
/// 4.1562 boss_headless_horseman_head: thrown by the body (SPELL_THROW_HEAD) it flees from the characters, selectable, and
/// laughs (its laugh line) every 30 s - the first 4 s after the throw - then 0-15 s later. Its phase (SPELL_HORSEMAN_BODY_PHASE
/// 42547 + phase) sets the health share it flies back at: 67 / 34 / 0 %. Below it (once): no damage, its auras gone, Head
/// Damaged (43101) and back to the body (42401) with its lost-head line. A lethal hit: no damage, Burning Body (43184) on the
/// body, the body killed by the head (Unit::Kill(me, owner)), the head despawns. Body Restored (42405) from the body: its
/// auras gone and back to the body. In combat with the zone at reset.
/// Deviations: the flight is a 26 s timed flee (MoveFleeing from the nearest character within 50 yd); the landing visual
/// (44241), Burning Body and the laugh spell (43129) are presentation, not kept; the throw, Head Damaged, Body Restored and
/// the way back (script effects) are the ports calling each other: the body's SetData(1, phase) at the throw, the head's
/// DoAction(-1) on the body for the way back (the body takes the head's health, as DoAction(GetHealth()) does).
struct PortHorsemanHead : LocalCreatureAI {
    uint8_t pct=0;uint32_t timer=0;bool handled=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {pct=0;timer=0;handled=false;setInCombatWithZone();}
    void setData(uint32_t type,uint32_t phase) override {
        if(type!=1)return; // SPELL_THROW_HEAD with SPELL_HORSEMAN_BODY_PHASE + phase
        pct=phase==0?67:phase==1?34:0;
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
        me().smartFleeTimedMs=26000;timer=26000;
    }
    void doAction(int32_t action) override {if(action==1)removeAllAuras();} // SPELL_BODY_RESTORED_INFO
    LocalRealmNpc* body(){auto* b=creatureUnit(me().npcSummoner);return b&&!b->dead?b:nullptr;}
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(damage>=me().health) {
            damage=0;
            if(auto* b=body())g.npcKillSelf(*b,players()); // Unit::Kill(me, owner): the body's loot owner takes the kill
            despawnOrUnsummon(me());
            return;
        }
        if(!handled&&pct&&uint64_t(me().health-damage)*100u<uint64_t(me().maxHealth)*pct) {
            handled=true;damage=0;removeAllAuras();talk(1);
            if(auto* b=body())doActionOf(*b,-1); // SPELL_THROW_HEAD_BACK
        }
    }
    void updateAI(uint32_t diff) override {
        timer+=diff;
        if(timer>=30000){timer=urand(0,15000);talk(0);}
    }
};

// port 23682 boss_headless_horseman Events/hallows_end.cpp
/// 4.1562 boss_headless_horseman: summoned by the Pumpkin Shrine's "Call the Headless Horseman." (pumpkinShrineSelected,
/// go_pumpkin_shrine::OnGossipSelect) at (1754, 1346, 17.5), manual despawn. The rhyme (42878 at the caller) starts the
/// talk event 2 s later, every 2 s: the third step his waypoint path 236820 with his entrance line, the fourth ends it.
/// Path point 12: attackable (ReplaceAllUnitFlags(NONE)), in combat with the zone, he attacks the caller 0.5 s later and
/// cleaves (42587) every 8 s from 7 s. A lethal hit: no damage, headless - school immunity (42556), regeneration 4 % a second
/// (42403), confused (43105), the cleave stops; the Head of the Horseman (23775) at 15 yd in a random direction with the
/// health it last had, its phase, and the phase advanced to at most 2; Whirlwind (43116) in 6 s (then 6 s on, 15 s off) and
/// the full-health check every second: full health sends Body Restored (42405) to the head, which flies back (42401).
/// Rejoined: full health, the headless auras and events gone, his rejoin line; phase 1: Conflagration (42380, with its line)
/// at a random target every 12.5 s from 6 s; phase 2: four Summon Pumpkin casts, the sprouting line, again every 15 s.
/// Death: his summons despawn, his death line, the Pumpkin Fiends within 100 yd despawn 0.5 s later. His slay line on each
/// character killed. Home reached: he despawns.
/// Deviations: the caller's four rhyme lines (Player::Say of broadcast texts 22695 / 22696 / 22720 / 22721) are not spoken -
/// the realm has no character chat a script speaks; the Earth Explosion trigger (42427), the head visual (42413), the camera
/// shakes (42909 / 42910) and the flight (SetDisableGravity, walk speed 5) are presentation, not kept - the path's heights
/// carry the flight. The headless auras are the port's state: the school immunity, the 4 % a second heal and a random walk
/// of 5 yd for the confusion. Whirlwind's periodic trigger is the port casting its tick (43118) every second while it
/// lasts. Summon Pumpkin's missile (42552 -> 42277) is the pumpkin (23694) summoned by the port at a random point 3-15 yd
/// around him (2 min). As in the reference, the cleave cancelled at the first head loss is never scheduled again (only path
/// point 12 schedules it). LFGMgr::FinishDungeon (LFG_DUNGEON_HEADLESS_HORSEMAN) has no counterpart: no DungeonEncounter row names him.
/// DATA_HORSEMAN_EVENT (5) is not stored: instance_scarlet_monastery ignores it.
struct PortHeadlessHorseman : LocalCreatureAI {
    enum : uint32_t { kHead=23775, kPumpkin=23694, kPumpkinFiend=23545, kCleave=42587, kConflagration=42380, kWhirlwindTick=43118,
                      kPath=236820 };
    enum : uint32_t { kEvTalk=1, kEvCleave=2, kEvWhirlwind=3, kEvCheckHealth=4, kEvConflagration=5, kEvSummonPumpkin=6, kEvFollow=7 };
    enum : uint8_t { kTalkEntrance=0, kTalkRejoined=1, kTalkConflagration=2, kTalkSprouting=3, kTalkDeath=4, kTalkPlayerDeath=5 };
    uint64_t playerGuid=0,headGuid=0;uint8_t talkCount=0,phase=0;bool inFight=false,headless=false,whirlwind=false;
    uint32_t savedHealth=0,regenMs=0,whirlMs=0;std::vector<uint64_t> summons;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        events.reset();despawnSummons();playerGuid=0;headGuid=0;talkCount=0;phase=0;inFight=false;savedHealth=0;
        setHeadless(false);whirlwind=false;whirlMs=0;
    }
    void despawnSummons(){for(const auto s:summons)if(auto* m=creatureUnit(s))despawnOrUnsummon(*m);summons.clear();}
    void setHeadless(bool on) {
        headless=on;regenMs=0;
        applySchoolImmunity(127,on); // SPELL_HORSEMAN_IMMUNITY (42556: SCHOOL_IMMUNITY 127)
        if(on)moveRandom(5.f);else if(inFight)moveRandom(0.f); // SPELL_HORSEMAN_BODY_REGEN_CONFUSE (43105)
    }
    /// go_pumpkin_shrine: CastSpell(player, SPELL_SUMMONING_RHYME_TARGET) - the body's SpellHitTarget.
    void rhymeAt(uint64_t player){playerGuid=player;events.schedule(kEvTalk,2000);}
    /// DoAction(health) from the head (its health kept for the next throw); -1: SPELL_THROW_HEAD_BACK at the body.
    void doAction(int32_t param) override {
        if(param!=-1){savedHealth=uint32_t(param);return;}
        if(auto* h=creatureUnit(headGuid)){savedHealth=h->health;despawnOrUnsummon(*h);}
        headGuid=0;
        me().health=me().maxHealth;setHeadless(false);whirlwind=false;whirlMs=0;
        for(const auto e:{kEvCheckHealth,kEvWhirlwind,kEvConflagration,kEvSummonPumpkin})events.cancel(e);
        talk(kTalkRejoined);
        if(phase==1)events.schedule(kEvConflagration,6000);
        else if(phase==2)events.schedule(kEvSummonPumpkin,6000);
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kTalkPlayerDeath);}
    void moveInLineOfSight(uint64_t) override {}
    void justEngagedWith(uint64_t) override {setInCombatWithZone();}
    void justReachedHome() override {despawnOrUnsummon(me());}
    void movementInform(uint32_t type,uint32_t point) override {
        if(type!=kLocalMotionWaypoint||point!=12)return;
        setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,false); // ReplaceAllUnitFlags(NONE)
        stopMoving();setReactState(2);setInCombatWithZone();inFight=true;
        events.schedule(kEvFollow,500);events.schedule(kEvCleave,7000);
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(headless){damage=0;return;}
        if(damage<me().health)return;
        damage=0;
        setHeadless(true);events.cancel(kEvCleave);
        const float a=float(urand(0,6283))/1000.f;
        if(auto* h=summon(kHead,me().x+15.f*std::cos(a),me().y+15.f*std::sin(a),me().z,me().orientation,kLocalSummonDead,0)) {
            headGuid=h->guid;
            if(savedHealth)h->health=std::min(savedHealth,h->maxHealth);
            setDataOn(*h,1,phase); // SPELL_THROW_HEAD, SPELL_HORSEMAN_BODY_PHASE + phase
            if(phase<2)++phase;
            events.schedule(kEvWhirlwind,6000);events.schedule(kEvCheckHealth,1000);
        }
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void justDied(uint64_t) override {
        despawnSummons();talk(kTalkDeath);
        for(auto* f:creaturesWithEntryInRange(kPumpkinFiend,100.f)){f->npcDespawnPending=true;f->npcDespawnDelayMs=500;}
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        if(headless) {
            regenMs+=diff;
            while(regenMs>=1000){regenMs-=1000;me().health=std::min(me().maxHealth,me().health+std::max(1u,me().maxHealth/25u));} // 42403: 4 % a second
        }
        if(whirlwind){whirlMs+=diff;while(whirlMs>=1000){whirlMs-=1000;doCastAOE(kWhirlwindTick,true);}}
        if(casting())return;
        if(inFight&&!updateVictim())return;
        switch(events.execute()) {
            case kEvTalk: {
                ++talkCount;
                if(!playerUnit(playerGuid))return;
                if(talkCount==3){moveWaypoint(kPath,false);talk(kTalkEntrance);}
                else if(talkCount>=4){talkCount=0;return;}
                events.repeat(2000);
                break;
            }
            case kEvFollow:
                if(auto* p=playerUnit(playerGuid)){g.npcMoveIdle(me());attackStart(me(),p->guid);}
                break;
            case kEvCleave:doCastVictim(kCleave);events.repeat(8000);break;
            case kEvWhirlwind:
                if(whirlwind){whirlwind=false;events.repeat(15000);break;}
                whirlwind=true;whirlMs=0;events.repeat(6000);
                break;
            case kEvCheckHealth:
                if(me().health>=me().maxHealth) {
                    if(auto* h=creatureUnit(headGuid))doActionOf(*h,1); // SPELL_BODY_RESTORED_INFO
                    doAction(-1); // the head's SPELL_THROW_HEAD_BACK
                    return;
                }
                events.repeat(1000);
                break;
            case kEvConflagration:
                if(const uint64_t t=selectTarget(Select::Random,0)){castSpell(t,kConflagration);talk(kTalkConflagration);}
                events.repeat(12500);
                break;
            case kEvSummonPumpkin:
                if(talkCount<4) {
                    ++talkCount;
                    const float a=float(urand(0,6283))/1000.f,r=float(urand(3,15));
                    summon(kPumpkin,me().x+r*std::cos(a),me().y+r*std::sin(a),me().z,0.f,kLocalSummonTimed,120000); // 42552 -> 42277
                    events.repeat(1);
                } else {talk(kTalkSprouting);talkCount=0;events.repeat(15000);}
                break;
            default:break;
        }
        if(inFight&&!headless)doMeleeAttackIfReady();
    }
};

// port 23694 boss_headless_horseman_pumpkin Events/hallows_end.cpp
/// 4.1562 boss_headless_horseman_pumpkin: at birth Squash Soul (42514) at the nearest character within 3 yd; 3 s later it
/// sprouts (42281, 5 s cast): a Pumpkin Fiend (23545, 30 s out of combat) in combat with the zone, and the pumpkin despawns.
/// It neither attacks nor reacts to sight. Deviations: Squash Soul (42514, MOD_DAMAGE_PERCENT_TAKEN on a character) is refused
/// by the generator and not registered - its cast fails; Sprouting's script effect is the port's summon at the cast's end
/// (3 + 5 s); the pumpkin aura (42294) and visual (42280) are presentation.
struct PortHorsemanPumpkin : LocalCreatureAI {
    uint32_t ms=0;bool done=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        ms=0;done=false;setReactState(0);
        if(const uint64_t p=selectNearbyPlayer(3.f))castSpell(p,42514,true); // SPELL_SQUASH_SOUL (refused: the cast fails)
    }
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        if(done)return;
        ms+=diff;
        if(ms<8000)return;
        done=true;
        if(auto* f=summon(23545,me().x,me().y,me().z,0.f,kLocalSummonTimedOutOfCombat,30000))doZoneInCombat(f);
        despawnOrUnsummon(me());
    }
};

/// 4.1562 go_pumpkin_shrine::OnGossipSelect (its menu 8891's "Call the Headless Horseman."): the gossip closes; with no
/// Headless Horseman within 100 yd of the character the Horseman (23682) appears at (1754, 1346, 17.5), manual despawn, and
/// casts the summoning rhyme at the character. DATA_HORSEMAN_EVENT is not consulted: instance_scarlet_monastery ignores it.
void pumpkinShrineSelected(LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    gossipClose(p);
    for(const auto& m:npcs)if(m.entry==23682u&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==p.mapId&&m.instanceId==p.instanceId&&
                               distance2(m.x,m.y,m.z,p.x,p.y,p.z)<=100.f*100.f)return;
    auto* h=npcSummonAt(p.mapId,p.instanceId,0,23682u,1754.f,1346.f,17.5f,0.f,kLocalSummonManual,0,0,players);
    if(!h)return;
    if(auto* ai=dynamic_cast<PortHeadlessHorseman*>(ensureCreatureAI(*h,players)))ai->rhymeAt(p.guid);
    LOG_INFO("[LOCAL_EVENT] headless horseman summoned instance=",p.instanceId," player=",p.guid);
}

// ---------------------------------------------------------------- 4.1821 Coren Direbrew (Events/brewfest.cpp)
// Blackrock Depths' Grim Guzzler (Brewfest, game event 24). The LFG holiday dungeon's FinishDungeon (287) has no
// counterpart, as for Ahune and the Headless Horseman (no DungeonEncounter row names him).

// port 23795 npc_direbrew_antagonist Events/brewfest.cpp
/// 4.1821 npc_direbrew_antagonist: Coren's three Dark Iron Antagonists. ACTION_ANTAGONIST_SAY_1 / _SAY_2 their intro lines;
/// ACTION_ANTAGONIST_HOSTILE (the fight's start): not immune to characters, FACTION_GOBLIN_DARK_IRON_BAR_PATRON (736), in
/// combat with the zone. JustEngagedWith: SAY_ANTAGONIST_COMBAT at the attacker.
struct PortDirebrewAntagonist : LocalCreatureAI {
    enum : int32_t { kActionSay1=-2, kActionSay2=-3, kActionHostile=-4 };
    using LocalCreatureAI::LocalCreatureAI;
    void doAction(int32_t action) override {
        switch(action) {
            case kActionSay1:talk(0);break;
            case kActionSay2:talk(1);break;
            case kActionHostile:setUnitFlag(kLocalUnitFlagImmuneToPc,false);setFaction(736);doZoneInCombat();break;
            default:break;
        }
    }
    void justEngagedWith(uint64_t who) override {talk(2,who);}
};

// port 32838 npc_minigob_manabonk Northrend/zone_dalaran.cpp
// P15 Minigob Manabonk (Dalaran; CONFIG_MINIGOB_MANABONK's default on). Reset: invisible, the target pick 1 s later. The pick:
// visible, Teleport Visual (51347) at itself, a random character in Dalaran (zone 4395) neither mounted nor flying - Minigob
// appears where it stands and wanders 10 yd; 30 s later Manabonked (61834) at the character and its letter (MailDraft of
// template 264: The Mischief Maker 44817), or with the character gone it leaves; 2 s later idle and the laugh
// (EMOTE_ONESHOT_LAUGH_NO_SHEATHE 153); 4 s later a walk to a point 15-40 yd off; 3 s later Improved Blink (61995) at itself,
// 1 s after that it leaves (its respawn brings the next round).
// Deviations: Manabonked carries its form only (its silence and mount dispel are not kept: the character is not mounted);
// the letter arrives at once (AzerothCore delays it 5-15 min) with the item's name as its subject (the template's text is
// client data); the 2 s cast time is not kept.
struct PortMinigobManabonk : LocalCreatureAI {
    enum : uint32_t { kTeleportVisual=51347, kImprovedBlink=61995, kLaugh=153,
                      evSelect=1, evPolymorph=2, evLaugh=3, evMove=4, evDespawnVisual=5, evDespawn=6 };
    uint64_t target=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setVisible(false);target=0;events.reset();events.schedule(evSelect,1000);}
    void moveInLineOfSight(uint64_t) override {}
    void justEngagedWith(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        events.update(diff);
        while(const uint32_t e=events.execute()) {
            auto& m=me();
            switch(e) {
                case evSelect: {
                    setVisible(true);doCastSelf(kTeleportVisual);
                    std::vector<LocalRealmPlayer*> picks;
                    for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==m.mapId&&p->instanceId==m.instanceId&&p->zoneId==kLocalDalaranZone&&
                                             !p->mountSpellId&&!p->mountCanFly)picks.push_back(p);
                    if(!picks.empty()) {
                        auto* p=picks[urand(0,uint32_t(picks.size()-1))];
                        target=p->guid;nearTeleportTo(p->x,p->y,p->z,p->orientation);moveRandom(10.f);
                    }
                    events.schedule(evPolymorph,30000);
                    break;
                }
                case evPolymorph: {
                    auto* p=playerUnit(target);
                    if(!p){despawnOrUnsummon(m);return;}
                    if(const auto* d=g.content->spell(kLocalManabonked);d&&d->unsupportedReason.empty()&&localApplyItemTriggeredAura(*p,*g.content,*d,m.guid))
                        stats(*p,*g.content,false);
                    if(g.content->item(kLocalMischiefMaker)&&g.pendingQuestMails.size()<256) { // SendMailToPlayer
                        LocalPendingQuestMail mail;mail.recipient=p->guid;
                        if(const auto* npc=g.content->npc(m.entry))mail.sender=npc->name;
                        if(const auto* item=g.content->item(kLocalMischiefMaker))mail.subject=item->name;
                        mail.items.push_back(LocalItemStack{kLocalMischiefMaker,1});
                        g.pendingQuestMails.push_back(std::move(mail));
                    }
                    LOG_INFO("[LOCAL_HOLIDAY] minigob manabonks player=",p->guid);
                    events.schedule(evLaugh,2000);
                    break;
                }
                case evLaugh:moveRandom(0.f);g.npcHandleEmote(m,kLaugh,players());events.schedule(evMove,4000);break;
                case evMove: {
                    const float a=float(urand(0,6283))/1000.f,d=float(urand(15,40));
                    const float x=m.x+d*std::cos(a),y=m.y+d*std::sin(a);
                    movePoint(0,x,y,g.groundZ(m.mapId,x,y,m.z));
                    events.schedule(evDespawnVisual,3000);events.schedule(evDespawn,4000);
                    break;
                }
                case evDespawnVisual:doCastSelf(kImprovedBlink);break;
                case evDespawn:despawnOrUnsummon(m);return;
                default:break;
            }
        }
    }
};

// port 26776 npc_direbrew_minion Events/brewfest.cpp
/// 4.1821 npc_direbrew_minion (the Direbrew Minion a mole machine's trap summons): Reset - FACTION_GOBLIN_DARK_IRON_BAR_PATRON
/// and in combat with the zone; IsSummonedBy hands it to Coren's summons (PortCorenDirebrew summons it itself).
struct PortDirebrewMinion : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setFaction(736);doZoneInCombat();}
};

// port 26822 npc_coren_direbrew_sisters Events/brewfest.cpp
// port 26764 npc_coren_direbrew_sisters Events/brewfest.cpp
// port 26822 npc_coren_direbrew_sisters (Ursula Direbrew)
/// 4.1821 npc_coren_direbrew_sisters (Ilsa and Ursula Direbrew): engaged, every 4 s from 2 s Chuck Mug (50276) at a random
/// unit of the threat list without Dark Brewmaiden's Brew (47331); the scheduler holds while casting.
/// P15 Ilsa's mug relay: her Send Mug Control Aura (47369, PERIODIC_DUMMY every 12 s; spell_send_mug_control_aura) casts the
/// Send Mug Target Picker (47370, spell_send_mug_target_picker): of the characters around her (TARGET_UNIT_SRC_AREA_ENEMY)
/// without Has Dark Brewmaiden's Brew, not the last one picked while another remains, a random one - Send First Mug (47333)
/// hands it Dark Brewmaiden's Brew (36748, Create Dark Brewmaiden's Brew 47345). Holding the brew is Has Dark Brewmaiden's
/// Brew (47331, the item's ON_PICKUP spell): every 10 s its Request Second Mug (47344, spell_request_second_mug; condition:
/// Ilsa) makes Ilsa within 100 yd cast Send Second Mug (47339) back - Dark Brewmaiden's Stun (47340: 6 s stun, its reagent
/// the brew taken). Drinking the brew first (its use, 47371: INEBRIATE 10, local_gameplay.cpp) ends it.
/// P15 Ursula's Barreled Control Aura (50278, cast at herself when engaged; spell_barreled_control_aura): its
/// PERIODIC_TRIGGER_SPELL every 18 s casts Barreled (47442: confuse, damage - its MOD_INCREASE_SPEED -30 is inert in
/// Unit::UpdateSpeed) with no explicit target, so at her victim (Spell::InitExplicitTargets).
/// Deviations: Port to Coren (52850 - they are summoned at Coren's spot anyway) is not carried; the missiles' flight times
/// are not kept (the brew and the stun land at once).
struct PortCorenDirebrewSister : LocalCreatureAI {
    enum : uint32_t { kChuckMug=50276, kHasDarkBrewmaidensBrew=47331, kIlsa=26764, kUrsula=26822, kBrew=36748, kStun=47340,
                      kBarreled=47442 };
    uint32_t mugMs=0,relayMs=0,barrelMs=0;uint64_t lastTarget=0;
    std::unordered_map<uint64_t,uint32_t> holders; // character -> ms holding the brew (47331's 10 s period)
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {mugMs=0;relayMs=0;barrelMs=0;lastTarget=0;holders.clear();}
    void justEngagedWith(uint64_t) override {mugMs=2000;if(entry==kIlsa)relayMs=12000;if(entry==kUrsula)barrelMs=18000;}
    void relay(uint32_t diff) {
        auto& m=me();
        if(relayMs>diff)relayMs-=diff;
        else {
            relayMs=12000;
            std::vector<LocalRealmPlayer*> picks;
            for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==m.mapId&&p->instanceId==m.instanceId&&g.npcCanAttack(*p,m)&&!totalItem(*p,kBrew))picks.push_back(p);
            if(picks.size()>1)std::erase_if(picks,[&](const LocalRealmPlayer* p){return p->guid==lastTarget;});
            if(!picks.empty()) {
                auto* p=picks[urand(0,uint32_t(picks.size()-1))];
                lastTarget=p->guid;
                if(addItem(*p,*g.content,kBrew,1)){questStatus(*p,*g.content);holders[p->guid]=0;}
                LOG_INFO("[LOCAL_HOLIDAY] ilsa sends a mug player=",p->guid);
            }
        }
        for(auto* p:players()) {
            if(!p||p->mapId!=m.mapId||p->instanceId!=m.instanceId||!totalItem(*p,kBrew)){if(p)holders.erase(p->guid);continue;}
            auto& held=holders[p->guid];held+=diff;
            if(held<10000)continue;
            held=0;
            if(p->dead||!p->health||distance2(p->x,p->y,p->z,m.x,m.y,m.z)>100.f*100.f)continue;
            removeItem(*p,kBrew,1);questStatus(*p,*g.content);holders.erase(p->guid);
            doCast(p->guid,kStun,true);
            LOG_INFO("[LOCAL_HOLIDAY] ilsa's second mug stuns player=",p->guid);
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(entry==kIlsa&&relayMs)relay(diff);
        if(barrelMs) { // the control aura ticks whether she casts or not (a triggered cast)
            if(barrelMs>diff)barrelMs-=diff;
            else {barrelMs=18000;doCastVictim(kBarreled,true);}
        }
        if(mugMs&&!casting()) {
            if(mugMs>diff)mugMs-=diff;
            else {
                if(const uint64_t t=selectTarget(Select::Random,0,0.f,false,true,-int32_t(kHasDarkBrewmaidensBrew)))castSpell(t,kChuckMug);
                mugMs=4000;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 23872 npc_coren_direbrew Events/brewfest.cpp
/// 4.1821 npc_coren_direbrew. Reset: events off, his summons gone, immune to characters, FACTION_FRIENDLY (35), the three
/// Dark Iron Antagonists (23795) summoned at their spots (TEMPSUMMON_DEAD_DESPAWN). A character in sight while idle: SAY_INTRO,
/// SAY_INTRO1 6 s later, the antagonists' first line 4 s after, SAY_INTRO2 and their second line 3 s after that. His gossip
/// (menu 11388) option 0: SAY_INSULT at the character and ACTION_START_FIGHT - not immune, FACTION_GOBLIN_DARK_IRON_BAR_PATRON
/// (736), in combat with the zone, the antagonists hostile; every 15 s from 15 s the mole machine (below), every 20 s from
/// 20 s Direbrew's Disarm (the precast 47407 at himself, which casts the grow 47409 and the disarm 47310); option 1 closes
/// the gossip. Under 66 % Ilsa Direbrew (26764), under 33 % Ursula Direbrew (26822) at his spot (dead despawn, in combat
/// with the zone); a sister that dies comes again 1 s later. His death: events off, his summons gone.
/// The mole machine: Summon Mole Machine Target Picker (47691, spell_direbrew_summon_mole_machine_target_picker: one random
/// enemy within 60 yd) -> Minion Summoner (47690): the Dark Iron Mole Machine (188508, 60 s) at the unit (within 1 yd); its
/// go_direbrew_mole_machine uses its linked trap 4 s later, whose spell (47375) summons a Direbrew Minion (26776, wild,
/// 180 s) at the machine.
/// CanBeSeen: only characters whose group is in the LFG dungeon Coren Direbrew (287) see him (LocalGameplay::npcVisibleTo).
/// P15 the precast's own MOD_ROOT (47407 at himself, 4 s): his chase held for its duration (combat movement off, stopped).
/// P15 go_direbrew_mole_machine (the machine's own GameObjectAI): 1 s after it appears, Mole Machine Emerge (50313) at it -
/// TARGET_UNIT_DEST_AREA_ENTRY 3 yd with no condition rows, so every unit there: KNOCK_BACK (speed 12, vertical 4, away from
/// the machine) and 5363-5637 physical damage; 4 s after it appears its linked trap fires (the minion, above).
/// Deviations: the emerge reaches the characters within 3 yd only (not creatures), its damage without armour; the machine's
/// door use (its animation) is not carried; of
/// the precast 47407 (spell_direbrew_disarm - the decoder refuses the scripted aura) only its root and what its OnApply
/// casts are carried, not the grow's stacking periodic (every 1 s one more stack of the size aura, 1.5 s shorter - a
/// visual); Reset's deletion of standing machines is not carried (they leave by their own 60 s).
struct PortCorenDirebrew : LocalCreatureAI {
    enum : uint32_t { kAntagonist=23795, kIlsa=26764, kUrsula=26822, kMinion=26776, kMoleMachine=188508, kGossipMenu=11388,
                      kDisarmGrow=47409, kDisarm=47310, kMoleMachineEmerge=50313,
                      evIntro1=1, evIntro2=2, evIntro3=3, evDisarm=4, evMoleMachine=5, evRespawnIlsa=6, evRespawnUrsula=7, evMinion=8,
                      evUnroot=9, evEmerge=10 };
    enum : uint8_t { kPhaseAll=1, kPhaseIntro=2, kPhaseOne=3, kPhaseTwo=4, kPhaseThree=5 };
    static constexpr float kAntagonistPos[3][4]={{895.3782f,-132.1722f,-49.66423f,2.6529f},{893.9837f,-133.2879f,-49.66541f,2.583087f},
                                                 {896.2667f,-130.483f,-49.66249f,2.600541f}};
    std::vector<uint64_t> summons;
    std::vector<std::array<float,4>> machines; // the machines whose trap fires next (go_direbrew_mole_machine's 4 s)
    std::vector<std::array<float,4>> emerging; // P15 the machines whose emerge comes next (go_direbrew_mole_machine's 1 s)
    using LocalCreatureAI::LocalCreatureAI;
    void despawnSummons() {
        for(const uint64_t id:summons)if(auto* m=creatureUnit(id))despawnOrUnsummon(*m);
        summons.clear();
    }
    void reset() override {
        events.reset();machines.clear();emerging.clear();setCombatMovement(true);
        despawnSummons();
        setUnitFlag(kLocalUnitFlagImmuneToPc,true);setFaction(35);
        events.setPhase(kPhaseAll);
        for(const auto& p:kAntagonistPos)summon(kAntagonist,p[0],p[1],p[2],p[3],kLocalSummonDead,0);
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(summons,s.guid);}
    void moveInLineOfSight(uint64_t who) override {
        if(!events.isInPhase(kPhaseAll)||!playerUnit(who))return;
        events.setPhase(kPhaseIntro);
        events.schedule(evIntro1,6000,0,kPhaseIntro);
        talk(0);
    }
    void antagonists(int32_t action) {for(const uint64_t id:summons)if(auto* m=creatureUnit(id);m&&m->entry==kAntagonist)doActionOf(*m,action);}
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t option) override {
        if(menu!=kGossipMenu)return;
        if(option==0){talk(3,player);doAction(-1);}
        else if(option==1){if(auto* p=playerUnit(player))g.gossipClose(*p);}
    }
    void doAction(int32_t action) override {
        if(action!=-1)return; // ACTION_START_FIGHT
        events.setPhase(kPhaseOne);
        setUnitFlag(kLocalUnitFlagImmuneToPc,false);setFaction(736);
        doZoneInCombat();
        antagonists(-4);
        events.schedule(evMoleMachine,15000);events.schedule(evDisarm,20000);
    }
    void summonSister(uint32_t sister) {if(auto* s=summon(sister,self->x,self->y,self->z,self->orientation,kLocalSummonDead,0))doZoneInCombat(s);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(healthBelowPctDamaged(66,damage)&&events.isInPhase(kPhaseOne)){events.setPhase(kPhaseTwo);summonSister(kIlsa);}
        else if(healthBelowPctDamaged(33,damage)&&events.isInPhase(kPhaseTwo)){events.setPhase(kPhaseThree);summonSister(kUrsula);}
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        if(s.entry==kIlsa)events.schedule(evRespawnIlsa,1000);
        else if(s.entry==kUrsula)events.schedule(evRespawnUrsula,1000);
    }
    void justDied(uint64_t) override {events.reset();machines.clear();emerging.clear();despawnSummons();}
    void updateAI(uint32_t diff) override {
        if(!updateVictim()&&!events.isInPhase(kPhaseIntro))return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evIntro1:talk(1);events.schedule(evIntro2,4000,0,kPhaseIntro);break;
                case evIntro2:antagonists(-2);events.schedule(evIntro3,3000,0,kPhaseIntro);break;
                case evIntro3:talk(2);antagonists(-3);break;
                case evRespawnIlsa:summonSister(kIlsa);break;
                case evRespawnUrsula:summonSister(kUrsula);break;
                case evMoleMachine: {
                    float x=0,y=0,z=0;bool found=false;
                    if(const uint64_t t=selectTarget(Select::Random,0,60.f,false)) {
                        if(auto* p=playerUnit(t)){x=p->x;y=p->y;z=p->z;found=true;}
                        else if(auto* m=creatureUnit(t)){x=m->x;y=m->y;z=m->z;found=true;}
                    }
                    if(found) {
                        g.npcRandomPoint(x,y,z,1.f,x,y,z);
                        if(summonGameObject(kMoleMachine,x,y,z,self->orientation,60000)) {
                            machines.push_back({x,y,z,self->orientation});
                            events.schedule(evMinion,4000);
                            emerging.push_back({x,y,z,self->orientation});events.schedule(evEmerge,1000); // P15
                        }
                    }
                    events.schedule(evMoleMachine,15000);
                    break;
                }
                case evMinion:
                    if(!machines.empty()) {
                        const auto at=machines.front();machines.erase(machines.begin());
                        summon(kMinion,at[0],at[1],at[2],at[3],kLocalSummonTimed,180000);
                    }
                    break;
                case evDisarm:
                    // spell_direbrew_disarm::OnApply of the precast (47407): the grow at himself, then the disarm; the
                    // precast's MOD_ROOT holds him 4 s (its SpellDuration 35)
                    setCombatMovement(false);stopMoving();events.schedule(evUnroot,4000);
                    doCastSelf(kDisarmGrow,true);doCastSelf(kDisarm);
                    events.schedule(evDisarm,20000);
                    break;
                case evUnroot:setCombatMovement(true);break;
                case evEmerge: // P15 go_direbrew_mole_machine: UseDoorOrButton, CastSpell(nullptr, SPELL_MOLE_MACHINE_EMERGE)
                    if(!emerging.empty()) {
                        const auto at=emerging.front();emerging.erase(emerging.begin());
                        for(auto* p:players()) {
                            if(!p||p->dead||!p->health||p->mapId!=self->mapId||p->instanceId!=self->instanceId||
                               distance2(p->x,p->y,p->z,at[0],at[1],at[2])>3.f*3.f)continue;
                            const float dx=p->x-at[0],dy=p->y-at[1],len=std::sqrt(dx*dx+dy*dy);
                            p->knockbackCos=len>0.001f?dx/len:std::cos(p->orientation);p->knockbackSin=len>0.001f?dy/len:std::sin(p->orientation);
                            p->knockbackSpeedXY=12.f;p->knockbackSpeedZ=4.f; // EffectBasePoints 120 / 10, MiscValue 40 / 10
                            ++p->knockbackSequence;if(!p->knockbackSequence)p->knockbackSequence=1;
                            const uint64_t id=p->guid;
                            g.npcAuraDamage(me(),*p,kMoleMachineEmerge,1,urand(5363,5637),players(),false);
                            LOG_INFO("[LOCAL_HOLIDAY] mole machine emerge player=",id);
                        }
                    }
                    break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1823 the Brewfest Dark Iron attack (Events/brewfest.cpp)
// The [DND] Brewfest Dark Iron Event Generator (23703) stands at Ironforge's and Orgrimmar's Brewfest camps while Brewfest
// (game event 24) runs (its event spawns 240011 / 240012). Won, its Summon Dark Iron Plans (48145 at Ironforge, 49318 at
// Orgrimmar: SUMMON_OBJECT_WILD at the caster, 900 s) places the Dark Iron Mole Machine Wreckage (189989 / 189990) - the
// starter objects of This One Time, When I Was Drunk... (12020 / 12192).

// port 23709 npc_dark_iron_guzzler Events/brewfest.cpp
/// 4.1823 npc_dark_iron_guzzler: passive, takes no damage (DamageTaken: damage = 0). Reset: FindNextKeg - the three
/// festive kegs of its map (Kalimdor: Drohn's 24372, T'chali's 24373, Gordok 23706; else Thunderbrew 23702, Barleybrew
/// 23700, Gordok 23706) in a random order, follow (1 yd) the first one alive within 100 yd; none: it leaves
/// (DisappearAndDie). Reaching the keg (MovementInform FOLLOW) starts the attack: Attack Keg (42393) at once and every
/// 2 s while the keg lives; a dead keg: FindNextKeg. Hit by a character's Toss Mug (42436, SpellHit): it dies at once.
/// Attack Keg itself is carried as its effect, the decoder refusing the spell (an area of entries on creatures):
/// SCHOOL_DAMAGE 7 + 1d1 = 8 physical to every festive keg within 7 yd of the Guzzler (TARGET_SRC_CASTER /
/// TARGET_UNIT_SRC_AREA_ENTRY, radius 37 = 7 yd, its conditions the five keg entries).
/// Deviations: the follow's arrival is the keg within that 7 yd (the spell's own reach) rather than MovementInform; the
/// Knockback Aura (42676: every 1 s 42674, a knockback of characters within 5 yd, a linked spell the decoder refuses),
/// the Mug Bounce Back (42522, a dummy with no script), the walk and the 1-in-21 Say lines (plain strings, no
/// creature_text) are not carried.
struct PortDarkIronGuzzler : LocalCreatureAI {
    enum : uint32_t { kPlayerMug=42436, kAttackKeg=42393, kKegDamage=8 };
    static constexpr float kKegRadius=7.f;
    uint32_t timerMs=0;uint64_t targetGuid=0;bool attacking=false;
    using LocalCreatureAI::LocalCreatureAI;
    static bool festiveKeg(uint32_t e){return e==23700||e==23702||e==23706||e==24372||e==24373;}
    void findNextKeg() {
        uint32_t entries[3]={23702,23700,23706};
        if(self->mapId==1){entries[0]=24372;entries[1]=24373;entries[2]=23706;}
        for(uint32_t i=2;i>0;--i)std::swap(entries[i],entries[urand(0,i)]);
        attacking=false;
        for(const uint32_t e:entries)if(auto* keg=findNearestCreature(e,100.f)) {
            moveFollow(keg->guid,1.f,std::atan2(self->y-keg->y,self->x-keg->x));
            targetGuid=keg->guid;
            return;
        }
        targetGuid=0;
        despawnOrUnsummon(*self); // no kegs found: DisappearAndDie
    }
    void attackKeg() {
        // Attack Keg 42393: every festive keg within 7 yd of the Guzzler takes 8 physical.
        std::vector<uint64_t> hit;
        for(auto& m:g.npcs)if(!m.dead&&!m.npcDespawned&&!m.npcUnsummoned&&festiveKeg(m.entry)&&m.mapId==self->mapId&&m.instanceId==self->instanceId&&
            distance2(self->x,self->y,self->z,m.x,m.y,m.z)<=kKegRadius*kKegRadius)hit.push_back(m.guid);
        for(const uint64_t id:hit)if(auto* keg=creatureUnit(id);keg&&!keg->dead)g.damageNpcByNpc(*keg,*self,kKegDamage,LocalMeleeOutcome::Hit,players(),kAttackKeg,1);
    }
    void reset() override {
        timerMs=0;targetGuid=0;
        setReactState(0);
        findNextKeg();
    }
    void damageTaken(uint64_t,uint32_t& damage) override {damage=0;}
    void spellHit(uint64_t,uint32_t spell) override {
        if(spell==kPlayerMug&&!self->dead)g.npcKillSelf(*self,players());
    }
    void updateAI(uint32_t diff) override {
        if(self->dead)return;
        if(targetGuid&&!attacking) {
            auto* keg=creatureUnit(targetGuid);
            if(keg&&!keg->dead&&withinDist(targetGuid,kKegRadius)){attacking=true;timerMs=0;attackKeg();}
        }
        timerMs+=diff;
        if(timerMs<2000)return;
        timerMs=0;
        if(!targetGuid)return;
        auto* keg=creatureUnit(targetGuid);
        if(keg&&!keg->dead){if(attacking)attackKeg();}
        else findNextKeg();
    }
};

// port 23894 npc_dark_iron_attack_mole_machine Events/brewfest.cpp
/// 4.1823 npc_dark_iron_attack_mole_machine (the [DND] Brewfest Dark Iron Spawn Bunny the generator summons): 3 s after it
/// appears, the Dark Iron Mole Machine (195305) at its spot (facing pi/4, 8 s); 2 s later a Dark Iron Guzzler (23709,
/// TEMPSUMMON_CORPSE_TIMED_DESPAWN 6 s), 3 s after that a second one, then it leaves 3 s later.
/// Deviation: the machine's door animation (SetLootState GO_READY, UseDoorOrButton) is not carried.
struct PortDarkIronMoleMachine : LocalCreatureAI {
    enum : uint32_t { kGuzzler=23709, kMoleMachine=195305 };
    uint32_t goMs=1,summonMs=0,leaveMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {goMs=1;summonMs=0;leaveMs=0;}
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        if(goMs) {
            goMs+=diff;
            if(goMs>=3000) {
                goMs=0;summonMs=1;
                summonGameObject(kMoleMachine,self->x,self->y,self->z,float(M_PI)/4.f,8000);
            }
        }
        if(summonMs) {
            summonMs+=diff;
            if(summonMs>=2000&&summonMs<10000){summon(kGuzzler,self->x,self->y,self->z,0.f,kLocalSummonCorpseTimed,6000);summonMs=10000;}
            if(summonMs>=13000&&summonMs<20000){summon(kGuzzler,self->x,self->y,self->z,0.f,kLocalSummonCorpseTimed,6000);summonMs=0;leaveMs=3000;}
        }
        if(leaveMs){if(leaveMs>diff)leaveMs-=diff;else{leaveMs=0;despawnOrUnsummon(*self);}}
    }
};

// port 17066 npc_midsummer_ribbon_pole_target Events/midsummer.cpp
// P15 the Ribbon Pole Debug Target at a pole's top (a summoned one - the pole trap's, at its foot - leaves at once). It finds
// its Fire Spiral Bunny (25303) within 10 yd or spawns one at itself (MANUAL_DESPAWN). Its dancers: the characters dancing at
// a pole (Ribbon Pole Periodic Visual, ribbonDancers) within 30 yd (the dancers' channel picks the nearest pole-top target
// in 30 yd: spell_midsummer_ribbon_pole_visual). Every 5 s with a dancer: Flame Ring (46842) or Flame Patch (46836) at it;
// every 15 s with two: the bunny's Ribbon Pole Firework (46847: a random point within 8 yd of the bunny, raised 20 yd -
// spell_midsummer_ribbon_pole_firework), with three two more 0.5 s and 1 s later, with five two more at 1.5 s and 2 s; every
// 10 s with three and fewer than three Ground Flowers (25518) within 20 yd: the bunny's Ground Flower (46969 -> Summon
// Ground Flower 45728: a Ground Flower for 60 s at a point within 5 yd); every 10 s with six: at two random dancers a Fire
// Spiral Bunny (10 s) whose Fire Spiral Visual (45421) reaches the pole's bunny; every 15 s with seven and fewer than four
// Big Dancing Flames (26267) within 20 yd: one 12 yd off at a random angle, facing the target (60 s).
// Deviations: the pole object's two flame casts come from the target itself; the firework's raised point is a 2 s Fire
// Spiral Bunny there casting the firework (the decoder runs the spell at its caster); the Ground Flower is summoned directly
// (its trigger missile refused).
struct PortRibbonPoleTarget : LocalCreatureAI {
    enum : uint32_t { kBunny=25303, kGroundFlower=25518, kDancingFlames=26267, kFlameRing=46842, kFlamePatch=46836,
                      kFirework=46847, kFireSpiral=45421 };
    uint64_t bunny=0;bool summoned=false;
    uint32_t cleanupMs=1000,circleMs=5000,fireworkMs=15000,flowerMs=10000,lavaMs=10000,flamesMs=15000;
    std::vector<uint32_t> extraFireworks; // ms until each extra firework of this round
    using LocalCreatureAI::LocalCreatureAI;
    void isSummonedBy(uint64_t) override {summoned=true;despawnOrUnsummon(*self);} // the trap's target at the foot
    void reset() override {if(self->npcSummonType&&!summoned){summoned=true;despawnOrUnsummon(*self);}} // (ToTempSummon)
    void moveInLineOfSight(uint64_t) override {}
    void justEngagedWith(uint64_t) override {}
    LocalRealmNpc* fireBunny() {
        if(auto* b=bunny?creatureUnit(bunny):nullptr;b&&!b->dead)return b;
        auto* b=findNearestCreature(kBunny,10.f,true);
        if(!b)b=doSpawnCreature(kBunny,0,0,0,0,kLocalSummonManual,0);
        bunny=b?b->guid:0;
        return b?creatureUnit(bunny):nullptr;
    }
    std::vector<LocalRealmPlayer*> dancers() {
        std::vector<LocalRealmPlayer*> out;auto& m=me();
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==m.mapId&&p->instanceId==m.instanceId&&g.ribbonDancers.count(p->guid)&&
                                 distance2(p->x,p->y,p->z,m.x,m.y,m.z)<=30.f*30.f)out.push_back(p);
        return out;
    }
    uint32_t around(uint32_t entry_,float range) {
        uint32_t count=0;auto& m=me();
        for(const auto& n:g.npcs)if(n.entry==entry_&&!n.dead&&!n.npcDespawned&&!n.npcUnsummoned&&n.mapId==m.mapId&&n.instanceId==m.instanceId&&
                                   distance2(n.x,n.y,n.z,m.x,m.y,m.z)<=range*range)++count;
        return count;
    }
    void firework() { // spell_midsummer_ribbon_pole_firework: a random point within 8 yd of the bunny, 20 yd up
        auto* b=fireBunny();if(!b)return;
        const float a=float(urand(0,6283))/1000.f,d=float(urand(0,800))/100.f;
        const float x=b->x+d*std::cos(a),y=b->y+d*std::sin(a),z=b->z+20.f;
        if(auto* t=summon(kBunny,x,y,z,0.f,kLocalSummonTimed,2000))castSpellBy(*t,t->guid,kFirework,true);
    }
    static bool tick(uint32_t& ms,uint32_t diff,uint32_t period){if(ms>diff){ms-=diff;return false;}ms=period;return true;}
    void updateAI(uint32_t diff) override {
        if(summoned)return;
        const auto list=dancers();const size_t n=list.size();
        tick(cleanupMs,diff,1000); // DoCleanupChecks: the list above is rebuilt each update
        if(tick(circleMs,diff,5000)&&n>=1)doCastSelf(urand(0,1)?kFlameRing:kFlamePatch);
        if(tick(fireworkMs,diff,15000)) {
            if(n>=2)firework();
            if(n>=3){extraFireworks.push_back(500);extraFireworks.push_back(1000);}
            if(n>=5){extraFireworks.push_back(1500);extraFireworks.push_back(2000);}
        }
        for(auto& ms:extraFireworks)ms=ms>diff?ms-diff:0;
        const size_t due=size_t(std::count(extraFireworks.begin(),extraFireworks.end(),0u));
        std::erase(extraFireworks,0u);
        for(size_t i=0;i<due;++i)firework();
        if(tick(flowerMs,diff,10000)&&n>=3&&around(kGroundFlower,20.f)<3)
            if(auto* b=fireBunny()) {
                const float a=float(urand(0,6283))/1000.f,d=float(urand(0,500))/100.f;
                const float x=b->x+d*std::cos(a),y=b->y+d*std::sin(a);
                g.npcSummon(*b,kGroundFlower,x,y,g.groundZ(b->mapId,x,y,me().z),a,kLocalSummonTimed,60000,0,false,players());
            }
        if(tick(lavaMs,diff,10000)&&n>=6)
            if(fireBunny()) {
                auto shuffled=list;
                for(size_t i=shuffled.size();i>1;--i)std::swap(shuffled[i-1],shuffled[urand(0,uint32_t(i-1))]);
                for(size_t i=0;i<2&&i<shuffled.size();++i) {
                    const uint64_t pole=bunny;auto* p=shuffled[i];
                    if(auto* s=summonByPlayer(p->guid,kBunny,p->x,p->y,p->z,0.f,kLocalSummonTimed,10000))castSpellBy(*s,pole,kFireSpiral,true);
                }
            }
        if(tick(flamesMs,diff,15000)&&n>=7&&around(kDancingFlames,20.f)<4) {
            const float a=float(urand(0,6283))/1000.f;
            doSpawnCreature(kDancingFlames,12.f*std::cos(a),12.f*std::sin(a),0,a+float(M_PI),kLocalSummonTimed,60000);
        }
    }
};

// port 27882 npc_brew_bubble Events/brewfest.cpp
// P15 the Brew Bubble (NullCreatureAI; BOTM - Bubble Brew - Summon Bubble 49823 summons it - in AzerothCore no spawn, row or
// script casts that summon or its Trigger Missile 50072, so the bubble is never seen there either). Reset: it wanders 15 yd.
// Another bubble within 1 yd in its sight: the one with as many Bubble Build Up (49828: MOD_SCALE +10 % per stack) stacks
// or more takes the other's stacks plus one (or the aura, first) and the other leaves; otherwise the other takes this one's
// stacks and this one leaves; the taker's 25 s life starts again (DoAction). 25 s after its last start it leaves.
// Deviation: the stacks are the port's own count, shown as the creature's scale (1 + 0.1 per stack); the aura is put on
// once for its look.
struct PortBrewBubble : LocalCreatureAI {
    enum : uint32_t { kBubbleBuildUp=49828 };
    uint32_t timer=0,stacks=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {timer=0;stacks=0;moveRandom(15.f);}
    void doAction(int32_t) override {timer=0;}
    void justEngagedWith(uint64_t) override {}
    void grow(uint32_t by) {
        if(!stacks)addAura(kBubbleBuildUp,guid);
        stacks+=by;self->npcScale=1.f+0.1f*float(stacks);
    }
    void moveInLineOfSight(uint64_t who) override {
        auto* other=creatureUnit(who);
        if(!other||other==self||other->entry!=entry||other->dead||!withinDist(who,1.f))return;
        auto* ai=dynamic_cast<PortBrewBubble*>(g.creatureAI(*other));
        if(!ai)return;
        if(stacks>=ai->stacks) {
            grow(stacks?ai->stacks+1:1);
            despawnOrUnsummon(*other);
            doAction(0);
        } else if(ai->stacks) {
            ai->grow(stacks);
            ai->doAction(0);
            despawnOrUnsummon(*self);
        }
    }
    void updateAI(uint32_t diff) override {
        timer+=diff;
        if(timer>=25000){timer=0;despawnOrUnsummon(*self);}
    }
};

// port 23808 npc_brewfest_super_brew_trigger Events/brewfest.cpp
// P15 the [DND] Brewfest Keg Move to Target the bartenders summon: Reset places the Super Brew Stein (186478, 30 s) at its
// spot; every 0.5 s a character within 2 yd (the first the search finds) casts Drunken Master (42696) at itself
// (startDrunkenMaster), the stein goes and the trigger dies (KillSelf).
struct PortSuperBrewTrigger : LocalCreatureAI {
    uint32_t timer=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {timer=0;setReactState(0);summonGameObject(186478,self->x,self->y,self->z,0.f,30000);} // AttackStart: nothing
    void moveInLineOfSight(uint64_t) override {}
    void justEngagedWith(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        timer+=diff;
        if(timer<500)return;
        timer=0;
        auto& m=me();
        for(auto* p:players()) {
            if(!p||p->dead||!p->health||p->mapId!=m.mapId||p->instanceId!=m.instanceId||distance2(p->x,p->y,p->z,m.x,m.y,m.z)>2.f*2.f)continue;
            g.startDrunkenMaster(*p);
            const uint64_t id=m.guid;
            g.despawnObjects([&](const LocalTransientObject& o){return o.owner==id;},players()); // RemoveAllGameObjects
            g.npcKillSelf(m,players());
            return;
        }
    }
};

// port 23703 npc_dark_iron_attack_generator Events/brewfest.cpp
/// 4.1823 npc_dark_iron_attack_generator. Every 2 s it checks the server clock: at minute 0 or 30 the attack starts
/// (and the check waits 300 s): the three festive kegs of its map (Kalimdor: Drohn's 24372, T'chali's 24373, Gordok 23706;
/// Eastern Kingdoms: Barleybrew 23700, Thunderbrew 23702, Gordok 23706) at their spots, passive, and the Dark Iron Herald
/// (24536, 300 s) at the generator. Every 3 s from 1.5 s a Spawn Bunny (23894) at a random point - Orgrimmar: 8-20 yd
/// around (1201.8, -4299.6, z 21.3); Ironforge: 0-20 yd around (-5157.1, -598.98, z 398.11) - which casts Spawn Mole
/// Machine (43563) at itself. At 280 s the bunnies stop; 20 s later the attack is won: Summon Dark Iron Plans at the
/// generator - the Dark Iron Mole Machine Wreckage 189990 (Kalimdor, 49318) or 189989 (48145) for 900 s - and Reset
/// (its summons gone, the check again 1 min later). The third keg killed (the kegs' Report Death 42655 at the generator)
/// loses it: Reset, the check 1 min later.
/// P15 EVENT_BARTENDER_SAY: from 5 s, every 12 s a random bartender of the map (Drohn / Thunderbrew, Voodoo / Barleybrew,
/// Gordok: 24492 / 23684, 24493 / 23683, 23685) within 100 yd; each third time it summons the Super Brew trigger (23808,
/// TIMED_OR_CORPSE 30 s) 15 yd in front of itself (PortSuperBrewTrigger below).
/// Deviations: the Herald's closing yells and the bartenders' Say lines (plain strings, no creature_text) and the Brewfest
/// Revelers' leaving and return (their SetData and month-long respawn) are not carried. The kegs' deaths are
/// counted as the generator's summons dying (each Report Death reaches the generator in AC).
struct PortDarkIronAttackGenerator : LocalCreatureAI {
    enum : uint32_t { kHerald=24536, kSpawnBunny=23894, kSpawnMoleMachine=43563, kPlansAlliance=189989, kPlansHorde=189990 };
    std::vector<uint64_t> summons;
    uint32_t checkMs=2000,moleMs=0,preFinishMs=0,finishMs=0,kegCounter=0,bartenderMs=0,thrown=0;
    using LocalCreatureAI::LocalCreatureAI;
    bool kalimdor() const {return self->mapId==1;}
    void despawnSummons() {
        const auto list=summons;summons.clear();
        for(const uint64_t id:list)if(auto* m=creatureUnit(id))despawnOrUnsummon(*m);
    }
    void reset() override {
        despawnSummons();
        checkMs=2000;moleMs=0;preFinishMs=0;finishMs=0;kegCounter=0;bartenderMs=0;thrown=0;
    }
    /// GetRandomBartender: one of the three entries of the map, the nearest within 100 yd.
    LocalRealmNpc* randomBartender() {
        static constexpr uint32_t kKalimdor[3]={24492,24493,23685},kEastern[3]={23684,23683,23685};
        return findNearestCreature((kalimdor()?kKalimdor:kEastern)[urand(0,2)],100.f,true);
    }
    void moveInLineOfSight(uint64_t) override {}
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(summons,s.guid);}
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        if(s.entry==kHerald||s.entry==kSpawnBunny)return;
        if(++kegCounter==3){reset();checkMs=60000;} // FinishEventDueToLoss
    }
    static bool allowStart() {
        const std::time_t now=std::time(nullptr);std::tm local{};
#if defined(_WIN32)
        localtime_s(&local,&now);
#else
        localtime_r(&now,&local);
#endif
        return local.tm_min==0||local.tm_min==30;
    }
    void keg(uint32_t entry_,float x,float y,float z,float o) {
        if(auto* k=summon(entry_,x,y,z,o,kLocalSummonManual,0))k->npcReactState=0;
    }
    void prepareEvent() {
        if(kalimdor()) {
            keg(24372,1183.69f,-4315.15f,21.1875f,0.750492f);
            keg(24373,1182.42f,-4272.45f,21.1182f,-1.02974f);
            keg(23706,1223.78f,-4296.48f,21.1707f,-2.86234f);
        } else {
            keg(23700,-5187.23f,-599.779f,397.176f,0.017453f);
            keg(23702,-5160.05f,-632.632f,397.178f,1.39626f);
            keg(23706,-5145.75f,-575.667f,397.176f,-2.28638f);
        }
        summon(kHerald,self->x,self->y,self->z,0.f,kLocalSummonTimed,300000);
        kegCounter=0;thrown=0;
        moleMs=1500;preFinishMs=280000;bartenderMs=5000;
    }
    void spawnMoleMachine() {
        const float angle=float(urand(0,6283))/1000.f;
        float x,y,z;
        if(kalimdor()){const float r=8.f+float(urand(0,1000))/1000.f*12.f;x=1201.8f+r*std::cos(angle);y=-4299.6f+r*std::sin(angle);z=21.3f;}
        else{const float r=float(urand(0,1000))/1000.f*20.f;x=-5157.1f+r*std::cos(angle);y=-598.98f+r*std::sin(angle);z=398.11f;}
        if(auto* bunny=summon(kSpawnBunny,x,y,z,0.f,kLocalSummonManual,0))castSpellBy(*bunny,bunny->guid,kSpawnMoleMachine,true);
    }
    void updateAI(uint32_t diff) override {
        if(checkMs) {
            if(checkMs>diff)checkMs-=diff;
            else if(allowStart()){prepareEvent();checkMs=300000;}
            else checkMs=2000;
        }
        if(moleMs) {
            if(moleMs>diff)moleMs-=diff;
            else{spawnMoleMachine();moleMs=3000;}
        }
        if(bartenderMs) { // EVENT_BARTENDER_SAY
            if(bartenderMs>diff)bartenderMs-=diff;
            else if(auto* sayer=(bartenderMs=12000,randomBartender());sayer&&++thrown==3) {
                thrown=0;
                const float x=sayer->x+15.f*std::cos(sayer->orientation),y=sayer->y+15.f*std::sin(sayer->orientation);
                g.npcSummon(*sayer,23808,x,y,sayer->z,0.f,kLocalSummonTimedOrCorpse,30000,0,false,players());
            }
        }
        if(preFinishMs) {
            if(preFinishMs>diff)preFinishMs-=diff;
            else{preFinishMs=0;moleMs=0;finishMs=20000;}
        }
        if(finishMs) {
            if(finishMs>diff)finishMs-=diff;
            else { // FinishAttackDueToWin, then EVENT_CHECK_HOUR again 1 min later
                finishMs=0;
                summonGameObject(kalimdor()?kPlansHorde:kPlansAlliance,self->x,self->y,self->z,self->orientation,900000);
                reset();checkMs=60000;
            }
        }
    }
};

// port 15872 npc_firework World/npcs_special.cpp
// port 15873 npc_firework World/npcs_special.cpp
// port 15874 npc_firework World/npcs_special.cpp
// port 15876 npc_firework World/npcs_special.cpp
// port 15877 npc_firework World/npcs_special.cpp
// port 15911 npc_firework World/npcs_special.cpp
// port 15912 npc_firework World/npcs_special.cpp
// port 15914 npc_firework World/npcs_special.cpp
// port 15918 npc_firework World/npcs_special.cpp
// port 15872 npc_firework World/npcs_special.cpp (and the other rocket clusters 15873 / 15874 / 15876 / 15877 / 15911 /
// 15912 / 15914, the Lucky Rocket Cluster's 15918)
// P15 npc_firework::Reset of a cluster placed on a Cluster Launcher (the rocket cluster item's summon, local_gameplay.cpp):
// in Moonglade within 100 yd (2D) of Omen's summon point (7558.99, -2840.00) and with no Omen corpse within 100 yd, urand(0, 9)
// - 0-3: a Minion of Omen (15466, CORPSE_TIMED_DESPAWN 20 s) within 5 yd, attacking the nearest player within 20 yd; 9: Omen
// (15467) at the summon point (MANUAL_DESPAWN: dead despawn). The only launchers carried stand by that shore, so the zone
// check is the distance's. NOT kept: the four firework objects, the launcher's animation, Lunar Fortune.
struct PortFirework : LocalCreatureAI {
    bool launched=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        if(launched)return;
        launched=true;
        auto& m=me();
        const float dx=m.x-kLocalOmenSummonPos[0],dy=m.y-kLocalOmenSummonPos[1];
        if(m.mapId!=1||m.instanceId||dx*dx+dy*dy>100.f*100.f)return;
        for(const auto& o:g.npcs)if(o.entry==kLocalOmen&&o.dead&&!o.npcDespawned&&!o.npcUnsummoned&&o.mapId==m.mapId&&
                                      distance2(o.x,o.y,o.z,m.x,m.y,m.z)<=100.f*100.f)return;
        const uint32_t roll=urand(0,9);
        if(roll<=3) {
            const float x=m.x+float(int(urand(0,1000))-500)/100.f,y=m.y+float(int(urand(0,1000))-500)/100.f;
            const uint64_t target=selectNearbyPlayer(20.f);
            if(auto* minion=summon(kLocalMinionOfOmen,x,y,m.z,0.f,kLocalSummonCorpseTimed,20000);minion&&target)attackStart(*minion,target);
        } else if(roll==9)summon(kLocalOmen,kLocalOmenSummonPos[0],kLocalOmenSummonPos[1],kLocalOmenSummonPos[2],kLocalOmenSummonPos[3],kLocalSummonManual,0);
        LOG_INFO("[LOCAL_HOLIDAY] rocket cluster omen roll=",roll," cluster=",m.guid);
    }
    void updateAI(uint32_t) override {}
};

// port 15467 npc_omen Kalimdor/zone_moonglade.cpp
// P15 Omen: immune to players while it walks to (7549.98, -2855.14, 456.97); there it takes that spot as home, becomes
// attackable and attacks the nearest player within 40 yd. In combat Cleave (15284) at the victim after 3-5 s, then every
// 8-10 s, and Starfall (26540) at a random target after 8-10 s, then every 14-16 s; an Elune's Candle hit (26374) removes
// its Starfall and puts the next one 14-16 s off. Death: Omen Summon Spotlight (26392) - the Giant Spotlight (15902) and
// the two Elune's Blessing traps (180876, 180877) at its spot for 5 min (SpellDuration 5).
struct PortOmen : LocalCreatureAI {
    enum : uint32_t { kCleave=15284, kStarfall=26540, kEluneCandle=26374, kPoint=1 };
    bool arrived=false,walking=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        scheduler.cancelAll();
        if(arrived||walking)return;
        walking=true;setUnitFlag(kLocalUnitFlagImmuneToPc,true);movePoint(kPoint,7549.977f,-2855.137f,456.9678f);
    }
    void movementInform(uint32_t type,uint32_t point) override {
        if(type!=kLocalMotionPoint||point!=kPoint||arrived)return;
        arrived=true;walking=false;setHomeHere();setUnitFlag(kLocalUnitFlagImmuneToPc,false);
        if(const uint64_t p=selectNearbyPlayer(40.f))attackStart(me(),p);
    }
    void scheduleStarfall(uint32_t lo,uint32_t hi) {
        scheduler.cancelGroup(2);
        scheduler.scheduleGroup(lo,hi,2,[this](LocalTaskContext& c){if(const uint64_t t=selectTarget(Select::Random))doCast(t,kStarfall);c.repeat(14000,16000);});
    }
    void justEngagedWith(uint64_t) override {
        scheduler.cancelAll();
        scheduler.schedule(3000,5000,[this](LocalTaskContext& c){doCastVictim(kCleave);c.repeat(8000,10000);});
        scheduleStarfall(8000,10000);
    }
    void spellHit(uint64_t,uint32_t spell) override {
        if(spell!=kEluneCandle)return;
        removeAurasDueToSpell(kStarfall);scheduleStarfall(14000,16000);
    }
    void justDied(uint64_t) override {
        auto& m=me();
        summon(kLocalGiantSpotlight,m.x,m.y,m.z,m.orientation,kLocalSummonTimed,300000);
        summonGameObject(kLocalEluneTrapBuff,m.x,m.y,m.z,m.orientation,300000);
        summonGameObject(kLocalEluneTrapCredit,m.x,m.y,m.z,m.orientation,300000);
        LOG_INFO("[LOCAL_HOLIDAY] omen died, spotlight at ",m.x,",",m.y);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        doMeleeAttackIfReady();
    }
};

// port 15902 npc_giant_spotlight Kalimdor/zone_moonglade.cpp
// P15 the Giant Spotlight: not selectable, gone after 5 min with the two traps (their own 5 min). The traps it stands on
// (GAMEOBJECT_TYPE_TRAP, environmental: AnyPlayerInObjectRangeCheck, activation radius diameter 8 x 0.5 = 4 yd, cooldown 1 s)
// are carried here: a living player within 4 yd sets off Elune's Blessing 180876 - its 26393 at every living player within
// 8 yd (SpellRadius 14; condition: a player, alive): the aura (+10 % stats, an hour) and spell_linked_spell 26394
// (QUEST_COMPLETE 8868: AreaExploredOrEventHappens for each of them) - and the QUESTCREDIT trap 180877's 26394 at the player
// who set it off.
struct PortGiantSpotlight : LocalCreatureAI {
    uint32_t cooldownMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setUnitFlag(kLocalUnitFlagNotSelectable,true);setReactState(0);}
    void credit(LocalRealmPlayer& p) {
        if(std::any_of(p.quests.begin(),p.quests.end(),[](const LocalQuestProgress& q){return q.id==kLocalElunesBlessingQuest&&q.status==LocalQuestStatus::Active;}))
            g.pendingScriptCommits.push_back({p.guid,kLocalPendingQuestEvent|(kLocalElunesBlessingQuest&~kLocalPendingQuestEvent),0,1});
    }
    void updateAI(uint32_t diff) override {
        if(cooldownMs>diff){cooldownMs-=diff;return;}
        cooldownMs=0;
        auto& m=me();
        LocalRealmPlayer* trigger=nullptr;
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==m.mapId&&p->instanceId==m.instanceId&&distance2(p->x,p->y,p->z,m.x,m.y,m.z)<=4.f*4.f){trigger=p;break;}
        if(!trigger)return;
        cooldownMs=1000;
        const auto* aura=g.content->spell(kLocalElunesBlessingAura);
        for(auto* p:players()) {
            if(!p||p->dead||!p->health||p->mapId!=m.mapId||p->instanceId!=m.instanceId||distance2(p->x,p->y,p->z,m.x,m.y,m.z)>8.f*8.f)continue;
            if(aura&&aura->unsupportedReason.empty()&&localApplyItemTriggeredAura(*p,*g.content,*aura,m.guid))stats(*p,*g.content,false);
            credit(*p);
        }
        credit(*trigger);
        LOG_INFO("[LOCAL_HOLIDAY] elune's blessing trap player=",trigger->guid," spotlight=",m.guid);
    }
};

// port 15077 npc_riggle_bassbait World/npcs_special.cpp
// P15 Riggle Bassbait (Stranglethorn Fishing Extravaganza). Every second CheckTournamentState: while the turn-in event (game
// event 90) runs and no one has won, he is a quest giver (UNIT_NPC_FLAG_QUESTGIVER) and says his start line once
// (ANNOUNCE_EVENT_BEGIN); otherwise not. While the pools event (15) runs the pools' end is armed; when it is over he says it
// once. His gossip: the quest list while a quest giver, then menu 7714 once there is a winner, else 7614. Rewarding Master
// Angler (8193) makes its character the winner (his winner line at them) and ends the quest giving. A winner older than a
// day resets the states when his AI starts. P15 the states are the realm's world states WORLD_STATE_STRANGLETHORN_VALE_FISHING_*
// 197-200 (localWorldState, in memory - not saved): HAS_WINNER (198) is what Apprentice Angler's (8194) CONDITION_WORLD_STATE reads.
struct PortRiggleBassbait : LocalCreatureAI {
    enum : uint32_t { kQuest=8193, kTurnInsEvent=90, kPoolsEvent=15, kMenuActive=7614, kMenuOver=7714, kQuestGiverFlag=2,
                      kPrevWinTime=197, kHasWinner=198, kAnnounceBegin=199, kAnnouncePoolsDespawn=200 };
    uint32_t timerMs=0;bool constructed=false;
    using LocalCreatureAI::LocalCreatureAI;
    bool eventActive(uint32_t id) const {return std::binary_search(g.activeWorldEvents.begin(),g.activeWorldEvents.end(),id);}
    void reset() override {
        // the constructor's check (once per AI): a winner older than a day (or none recorded) resets the announcements and the winner
        if(constructed)return;
        constructed=true;
        if(uint32_t(std::time(nullptr))-localWorldState(kPrevWinTime)>86400u)
            {localSetWorldState(kAnnounceBegin,1);localSetWorldState(kAnnouncePoolsDespawn,0);localSetWorldState(kHasWinner,0);}
    }
    void questGiving(bool on) {
        me().questGiver=on;
        const uint32_t flags=g.npcEffectiveFlags(me());
        setNpcFlags(on?(flags|kQuestGiverFlag):(flags&~kQuestGiverFlag));
    }
    void updateAI(uint32_t diff) override {
        if(timerMs>diff){timerMs-=diff;return;}
        timerMs=1000;
        if(eventActive(kTurnInsEvent)&&!localWorldState(kHasWinner)) {
            if(!me().questGiver)questGiving(true);
            if(localWorldState(kAnnounceBegin)){talk(0);localSetWorldState(kAnnounceBegin,0);}
        } else if(me().questGiver)questGiving(false);
        if(eventActive(kPoolsEvent))localSetWorldState(kAnnouncePoolsDespawn,1);
        else if(localWorldState(kAnnouncePoolsDespawn)){talk(1);localSetWorldState(kAnnouncePoolsDespawn,0);}
    }
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return false;
        const uint32_t menu=localWorldState(kHasWinner)?kMenuOver:kMenuActive;
        sendGossipPage(*p,menu,{},g.gossipTextId(*p,*self,menu),true);
        return true;
    }
    void questReward(uint64_t player,uint32_t quest) override {
        if(quest!=kQuest)return;
        questGiving(false);talk(2,player);
        localSetWorldState(kPrevWinTime,uint32_t(std::time(nullptr)));localSetWorldState(kHasWinner,1);
        LOG_INFO("[LOCAL_HOLIDAY] fishing extravaganza winner player=",player);
    }
};

// port 38294 npc_elder_clearwater World/npcs_special.cpp
// P15 Elder Clearwater (the Kalu'ak Fishing Derby). Every second, by the realm's local wall clock: at 13:55 his warning, at
// 14:00 the start, at 15:00 the end (each once per AI). His quests: until someone finishes, only the Kalu'ak Fishing Derby
// (24803) can be turned in at him; rewarding it ends the derby (DATA_DERBY_FINISHED) with his winner line at its character,
// and from then on only his other quest (24806). The derby state lives with his AI, as in AzerothCore.
struct PortElderClearwater : LocalCreatureAI {
    enum : uint32_t { kQuestDerby=24803 };
    bool finished=false,preWarning=false,startWarning=false,finishWarning=false;uint32_t timerMs=1000;
    using LocalCreatureAI::LocalCreatureAI;
    void updateAI(uint32_t diff) override {
        if(timerMs>diff){timerMs-=diff;return;}
        timerMs=1000;
        const std::time_t now=std::time(nullptr);std::tm local{};
#if defined(_WIN32)
        localtime_s(&local,&now);
#else
        localtime_r(&now,&local);
#endif
        if(!preWarning&&local.tm_hour==13&&local.tm_min==55){talk(0);preWarning=true;}
        if(!startWarning&&local.tm_hour==14&&local.tm_min==0){talk(1);startWarning=true;}
        if(!finishWarning&&local.tm_hour==15&&local.tm_min==0){talk(3);finishWarning=true;}
    }
    bool questTurnInAllowed(uint64_t,uint32_t quest) override {return finished?quest!=kQuestDerby:quest==kQuestDerby;}
    void questReward(uint64_t player,uint32_t quest) override {
        if(finished||quest!=kQuestDerby)return;
        finished=true;talk(2,player);
        LOG_INFO("[LOCAL_HOLIDAY] kalu'ak fishing derby winner player=",player);
    }
};

// port 14822 npc_sayge World/npcs_special.cpp
// P15 Sayge (the Darkmoon Faire's fortune teller). His gossip: the quest list, and while none of his eight Dark Fortunes is on
// the character's cooldown, his hello option (menu 6186). The story pages: 6186 -> 6185 (text 7340: slay / turn over /
// confiscate / let him go) -> 6187 / 6208 / 6209 / 6210 (texts 7341 / 7361 / 7362 / 7363), whose answers cast a Dark
// Fortune at the character - 6187: Damage, Resistance, Armor; 6208: Spirit, Intellect, Resistance; 6209: Stamina, Strength,
// Agility; 6210: Intellect, Spirit, Armor - and put that spell on a 2 h cooldown (AddSpellCooldown) -> 6211 (text 7364) ->
// the fortune: his Darkmoon Faire Fortune (23765: the card 19422) and text 7365. The cooldowns live with his AI here
// (not saved, deviation); the Dark Fortunes are the character's 2 h auras with him as caster.
struct PortSayge : LocalCreatureAI {
    enum : uint32_t { kMenuHello=6186, kMenu1=6185, kMenuSlay=6187, kMenuTurnOver=6208, kMenuConfiscate=6209, kMenuLetGo=6210, kMenuEnd=6211,
                      kMenuFortune=6212, kText1=7340, kTextSlay=7341, kTextTurnOver=7361, kTextConfiscate=7362, kTextLetGo=7363, kTextEnd=7364,
                      kTextFortune=7365, kCooldownSeconds=7200 };
    std::unordered_map<uint64_t,uint32_t> cooldownUntil; // character -> the end of its Dark Fortune cooldown (wall seconds)
    using LocalCreatureAI::LocalCreatureAI;
    bool onCooldown(uint64_t player) const {
        const auto it=cooldownUntil.find(player);return it!=cooldownUntil.end()&&uint32_t(std::time(nullptr))<it->second;
    }
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return false;
        const uint32_t menu=g.npcGossipMenuId(*self);
        if(onCooldown(player))sendGossipPage(*p,menu,{},g.gossipTextId(*p,*self,menu),true);
        else sendGossipPage(*p,kMenuHello,{0},g.gossipTextId(*p,*self,menu),true);
        return true;
    }
    void fortune(LocalRealmPlayer& p,uint32_t spell) {
        if(const auto* d=g.content->spell(spell);d&&d->unsupportedReason.empty()&&localApplyItemTriggeredAura(p,*g.content,*d,guid))stats(p,*g.content,false);
        cooldownUntil[p.guid]=uint32_t(std::time(nullptr))+kCooldownSeconds;
        LOG_INFO("[LOCAL_HOLIDAY] sayge's dark fortune player=",p.guid," spell=",spell);
    }
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t option) override {
        auto* p=playerUnit(player);if(!p)return;
        static constexpr uint32_t answers[4][3]={{kLocalSaygeDamage,kLocalSaygeResistance,kLocalSaygeArmor},
                                                 {kLocalSaygeSpirit,kLocalSaygeIntellect,kLocalSaygeResistance},
                                                 {kLocalSaygeStamina,kLocalSaygeStrength,kLocalSaygeAgility},
                                                 {kLocalSaygeIntellect,kLocalSaygeSpirit,kLocalSaygeArmor}};
        switch(menu) {
            case kMenuHello:if(onCooldown(player)){g.gossipClose(*p);return;}sendGossipPage(*p,kMenu1,{0,1,2,3},kText1,false);return;
            case kMenu1:
                switch(option){case 0:sendGossipPage(*p,kMenuSlay,{0,1,2},kTextSlay,false);return;
                               case 1:sendGossipPage(*p,kMenuTurnOver,{0,1,2},kTextTurnOver,false);return;
                               case 2:sendGossipPage(*p,kMenuConfiscate,{0,1,2},kTextConfiscate,false);return;
                               case 3:sendGossipPage(*p,kMenuLetGo,{0,1,2},kTextLetGo,false);return;}
                break;
            case kMenuSlay:case kMenuTurnOver:case kMenuConfiscate:case kMenuLetGo:{
                const size_t row=menu==kMenuSlay?0:menu==kMenuTurnOver?1:menu==kMenuConfiscate?2:3;
                if(option<3&&!onCooldown(player))fortune(*p,answers[row][option]);
                sendGossipPage(*p,kMenuEnd,{0},kTextEnd,false);return;}
            case kMenuEnd:
                if(addItem(*p,*g.content,kLocalSaygeFortuneItem,1))questStatus(*p,*g.content);
                sendGossipPage(*p,kMenuFortune,{},kTextFortune,false);return;
            default:break;
        }
        g.gossipClose(*p);
    }
};
