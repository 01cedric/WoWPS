// the open bosses of Zul'Aman (map 568) and Ahn'Qiraj Temple (map 531), ported from the pinned AzerothCore
// scripts. A spell the generator refuses is carried in the port (its effect reproduced where the realm has the means,
// each such place commented as a deviation); every spell a port casts through the realm is listed in creature_ports.json.

/// 4.1545 the shared pieces: the living characters of the creature's instance, a near teleport of a character
/// (Unit::NearTeleportTo, as npcTeleportPlayerTo), the creature's own m_Events (BasicEvents that run whatever the
/// scheduler does - a cast does not hold them), a point at a distance and angle.
struct ZaAqEvents {
    struct Ev { uint32_t left=0; uint8_t group=0; std::function<void()> fn; };
    std::vector<Ev> list;
    void add(uint32_t ms,std::function<void()> fn,uint8_t group=0){list.push_back({ms,0,std::move(fn)});list.back().group=group;}
    void cancelGroup(uint8_t group){std::erase_if(list,[&](const Ev& e){return e.group==group;});}
    void killAll(){list.clear();}
    void update(uint32_t diff) {
        std::vector<std::function<void()>> due;
        for(auto& e:list){if(e.left>diff)e.left-=diff;else{e.left=0;due.push_back(e.fn);}}
        std::erase_if(list,[](const Ev& e){return e.left==0;});
        for(auto& fn:due)fn();
    }
};
static std::vector<LocalRealmPlayer*> zaAqPlayers(const LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players,float range=0.f) {
    std::vector<LocalRealmPlayer*> out;
    for(auto* p:players)if(p&&!p->dead&&p->health&&p->mapId==n.mapId&&p->instanceId==n.instanceId&&
        (range<=0.f||distance2(p->x,p->y,p->z,n.x,n.y,n.z)<=range*range))out.push_back(p);
    return out;
}
void zaAqTeleportPlayer(LocalRealmPlayer& p,float x,float y,float z,float o) {
    if(p.dead||p.flight.active)return;
    p.x=x;p.y=y;p.z=z;p.orientation=o;p.transportEntry=0;p.portalCooldown=2;++p.positionRevision;finishLocalTeleport(p,*content);
}
/// Unit::HasInArc: the point within `arc` (the whole arc, centred on the orientation) of the creature's facing.
static bool zaAqInArc(const LocalRealmNpc& n,float arc,float x,float y) {
    float a=std::atan2(y-n.y,x-n.x)-n.orientation;
    while(a>float(M_PI))a-=float(2*M_PI);
    while(a<-float(M_PI))a+=float(2*M_PI);
    return std::fabs(a)<=arc/2.f;
}

// ================================================================ Zul'Aman
// port 24239 boss_hexlord_malacrass EasternKingdoms/ZulAman/boss_hexlord.cpp
/// 4.1545 boss_hexlord_malacrass: the four adds (one of each pair, the same pair after a wipe) at his reset and in combat
/// with the zone at his aggro; from 80 % Drain Power every 30 s (1 s first) with SAY_DRAIN_POWER; every 40 s (30 s
/// first) Spirit Bolts, the class abilities cancelled, and 10 s later a temp trigger (23920, 30 s, not selectable, display
/// 11686) following him casts Siphon Soul on a random character within 70 yd, whose class (shadow priest under Shadowform)
/// picks the row of the class table he uses from then on (a random one of its three, at its cooldown; self, victim, a
/// random enemy within 100 yd, the friend missing the most health within 50 yd); the kill lines. Deviations: Drain Power
/// (44131, refused - its StackAmount 99999, and 44132's 999, are above the realm's 255) is carried: each cast counts one
/// stack per character within its 50000 yd on him (44132, kept as a uint32, never wrapped - no aura in a list) and one on
/// the character (44131, -1 % damage done); both last 60 s, refreshed by each cast; his spells' damage takes +1 % a stack
/// (spellHitDamage - his melee has no such hook) and a character's damage on him -1 % a stack (damageTaken - its damage on
/// others is not reduced); the scale parts (MOD_SCALE) are not shown. The Drain Power delay near Spirit Bolts
/// (GetNextGroupOccurrence, whose timers the reference itself marks wrong) is not run. The refused rows of the class table
/// are not cast (refusedAbility).
struct PortHexLordMalacrass : LocalBossAI {
    enum : uint32_t { kSpiritBolts=43383, kSiphonSoul=43501, kShadowForm=15473, kTempTrigger=23920, kGroupClass=1, kGroupDrain=2,
                      kSayAggro=0, kSayKillOne=1, kSayKillTwo=2, kSayDrainPower=3 };
    enum Target : uint8_t { Self, Victim, Enemy, Heal, Buff };
    struct Ability { uint32_t spell; Target target; uint32_t cooldown; };
    static constexpr Ability kAbilities[13][3]={
        {{43443,Self,10000},{43442,Self,10000},{43441,Victim,6000}}, // 0 fallback warrior
        {{43443,Self,10000},{43442,Self,10000},{43441,Victim,6000}}, // 1 warrior
        {{43429,Self,10000},{43451,Heal,10000},{43430,Self,10000}},  // 2 paladin
        {{43444,Self,10000},{43447,Self,10000},{43449,Self,10000}},  // 3 hunter
        {{43461,Victim,3000},{43547,Self,10000},{43433,Enemy,10000}},// 4 rogue
        {{44416,Heal,10000},{41372,Heal,10000},{43432,Self,10000}},  // 5 priest
        {{57599,Enemy,2000},{43265,Self,10000},{97630,Enemy,5000}},  // 6 death knight
        {{43436,Self,10000},{43548,Heal,10000},{43435,Enemy,8000}},  // 7 shaman
        {{41383,Enemy,5000},{43428,Enemy,5000},{43427,Enemy,2000}},  // 8 mage (ABILITY_TARGET_SPECIAL falls to an enemy)
        {{43439,Enemy,10000},{43440,Enemy,10000},{43522,Enemy,10000}},// 9 warlock
        {{43443,Self,10000},{43442,Self,10000},{43441,Victim,6000}}, // 10 fallback warrior
        {{43421,Heal,10000},{43420,Self,10000},{43545,Enemy,8000}},  // 11 druid
        {{43550,Enemy,15000},{41374,Enemy,5000},{41375,Enemy,10000}} // 12 shadow priest
    };
    static constexpr float kAddPos[4][4]={{128.48448f,923.04285f,33.97255f,1.588249564170837402f},{122.60526f,923.24536f,33.97256f,1.570796370506286621f},
                                          {111.69282f,923.15314f,33.972576f,1.570796370506286621f},{105.40299f,923.3421f,33.972588f,1.553343057632446289f}};
    static constexpr uint32_t kAddSets[4][2]={{24241,24240},{24243,24242},{24244,24245},{24246,24247}};
    uint8_t currentClass=0;uint32_t classTimer=10000;std::vector<uint8_t> creatureIndex;
    std::map<uint64_t,std::pair<uint32_t,uint32_t>> drained; // character -> 44131 stacks, ms left
    uint32_t drainStacks=0,drainLeft=0;                       // 44132 on him
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        currentClass=0;classTimer=10000;drained.clear();drainStacks=0;drainLeft=0;
        spawnAdds();
        scheduleHealthCheck({80},[this]{
            scheduler.scheduleGroup(1000,kGroupDrain,[this](LocalTaskContext& c){drainPower();talk(kSayDrainPower);c.repeat(30000);});
        });
    }
    void spawnAdds() {
        if(creatureIndex.empty()){for(uint8_t i=0;i<4;++i){const uint8_t flip=uint8_t(urand(0,1));summon(kAddSets[i][flip],kAddPos[i][0],kAddPos[i][1],kAddPos[i][2],kAddPos[i][3],kLocalSummonDead,0);creatureIndex.push_back(flip);}}
        else for(uint8_t i=0;i<4;++i)summon(kAddSets[i][creatureIndex[i]],kAddPos[i][0],kAddPos[i][1],kAddPos[i][2],kAddPos[i][3],kLocalSummonDead,0);
    }
    /// 44131 carried (see the deviation above).
    void drainPower() {
        const auto list=zaAqPlayers(me(),players(),50000.f);
        for(auto* p:list){auto& d=drained[p->guid];d.first=std::min<uint32_t>(d.first+1u,99999u);d.second=60000;}
        drainStacks=std::min<uint32_t>(drainStacks+uint32_t(list.size()),999u);if(drainStacks)drainLeft=60000;
        LOG_INFO("[LOCAL_BOSS_PORT] hexlord drain power npc=",me().guid," stacks=",drainStacks);
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayAggro);
        for(const auto id:summons)if(auto* m=g.npc(id);m&&!m->dead)doZoneInCombat(m);
        scheduleTimedEvent(30000,30000,[this]{
            scheduler.cancelGroup(kGroupClass);
            doCastSelf(kSpiritBolts);
            scheduler.schedule(10000,[this](LocalTaskContext&){
                auto* trigger=summon(kTempTrigger,me().x,me().y,me().z,me().orientation,kLocalSummonTimed,30000);if(!trigger)return;
                const uint64_t target=selectTarget(Select::Random,0,70.f,true);if(!target)return;
                trigger->displayId=11686;g.npcSetUnitFlags(*trigger,kLocalUnitFlagNotSelectable,true);
                castSpellBy(*trigger,target,kSiphonSoul,true);
                moveFollowBy(*trigger,me().guid,0.f,0.f);
                if(auto* p=playerUnit(target))currentClass=localPlayerHasAura(*p,kShadowForm)?uint8_t(12):uint8_t(std::min<uint32_t>(p->classId,11u));
                scheduler.scheduleGroup(classTimer,kGroupClass,[this](LocalTaskContext& c){useAbility();c.repeat(classTimer);});
            });
        },40000);
    }
    void useAbility() {
        const auto& a=kAbilities[currentClass][urand(0,2)];
        uint64_t target=0;
        switch(a.target) {
            case Self:target=me().guid;break;
            case Victim:target=victim();break;
            case Heal:if(auto* f=doSelectLowestHpFriendly(50.f,0))target=f->guid;break;
            case Buff:{const auto list=doFindFriendlyMissingBuff(50.f,a.spell);if(!list.empty())target=list.front()->guid;break;}
            default:target=selectTarget(Select::Random,0,100.f,true);break;
        }
        if(target&&!refusedAbility(a.spell))doCast(target,a.spell,false);
        classTimer=a.cooldown;
    }
    /// The class rows the generator refuses (not cast - the turn passes at its cooldown): Death and Decay 43265, Lifebloom
    /// 43421, Unstable Affliction 43522 (their scripts or conditions), Whirlwind 43442, Mind Control 43550, Pain
    /// Suppression 44416 (their effects), Spell Reflection 43443 (its proc), the three traps 43444 / 43447 / 43449 (their
    /// objects), Blood Worms 97630 (not in the client's data).
    static bool refusedAbility(uint32_t spell) {
        switch(spell){case 43265:case 43421:case 43522:case 43442:case 43550:case 44416:case 43443:case 43444:case 43447:case 43449:case 97630:return true;default:return false;}
    }
    void updateAI(uint32_t diff) override {
        for(auto it=drained.begin();it!=drained.end();){if(it->second.second>diff){it->second.second-=diff;++it;}else it=drained.erase(it);}
        if(drainLeft){if(drainLeft>diff)drainLeft-=diff;else{drainLeft=0;drainStacks=0;}}
        LocalBossAI::updateAI(diff);
    }
    void spellHitDamage(uint64_t,uint32_t,uint32_t& damage) override {if(drainStacks)damage=uint32_t(std::min<uint64_t>(uint64_t(damage)*(100u+drainStacks)/100u,1000000u));}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(const auto it=drained.find(attacker);it!=drained.end())damage=it->second.first>=100?0u:damage*(100u-it->second.first)/100u;
        LocalBossAI::damageTaken(attacker,damage);
    }
    void killedUnit(uint64_t) override {talk(urand(0,1)?kSayKillOne:kSayKillTwo);}
};

// port 24240 boss_alyson_antille EasternKingdoms/ZulAman/boss_hexlord.cpp
/// 4.1545 boss_alyson_antille: at her aggro the friends within 100 yd (Malacrass and the other adds); every 10 s Dispel
/// Magic on the first living friend within 40 yd (the list reversed half the time), else on a character within 40 yd;
/// every 2.5 s Flash Heal on the first wounded friend within 40 yd; every 30 s Arcane Torrent.
struct PortAlysonAntille : LocalCreatureAI {
    enum : uint32_t { kArcaneTorrent=33390, kDispelMagic=43577, kFlashHeal=43575 };
    std::vector<uint64_t> friends;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {scheduler.cancelAll();friends.clear();}
    void justEngagedWith(uint64_t) override {
        friends.clear();
        for(const uint32_t e:{24239u,24244u,24243u,24246u,24242u,24245u,24247u})for(auto* m:creaturesWithEntryInRange(e,100.f))friends.push_back(m->guid);
        scheduleTimedEvent(10000,10000,[this]{
            if(urand(0,1))std::reverse(friends.begin(),friends.end());
            for(const auto id:friends)if(auto* f=g.npc(id);f&&!f->dead&&within2d(*f,40.f)){doCast(id,kDispelMagic);return;}
            for(auto* p:zaAqPlayers(me(),players()))if(std::hypot(p->x-me().x,p->y-me().y)<=40.f){doCast(p->guid,kDispelMagic);return;}
        },10000);
        scheduleTimedEvent(2500,2500,[this]{
            if(urand(0,1))std::reverse(friends.begin(),friends.end());
            for(const auto id:friends)if(auto* f=g.npc(id);f&&!f->dead&&within2d(*f,40.f)&&f->health<f->maxHealth){doCast(id,kFlashHeal);return;}
        },2500);
        scheduleTimedEvent(30000,30000,[this]{doCastSelf(kArcaneTorrent);},30000);
    }
    bool within2d(const LocalRealmNpc& m,float r){return std::hypot(m.x-me().x,m.y-me().y)<=r;}
    void updateAI(uint32_t diff) override {if(!updateVictim())return;scheduler.update(diff);doMeleeAttackIfReady();}
};

// port 23578 boss_janalai EasternKingdoms/ZulAman/boss_janalai.cpp
/// 4.1545 boss_janalai: her reset respawns the eggs within 100 yd (and despawns her own hatchlings); at 35 % SAY_ALL_EGGS,
/// back to her spot and Hatch All Eggs; at 20 % Enrage (the 5 min enrage cancelled); 10 min Berserk. Every 20-40 s (30 s
/// first) the bombing: SAY_FIRE_BOMBS, to her spot, the fire walls (ten 23920s with Fire Wall, 15 s), forty bombs in the
/// 44 x 51 yd area, Teleport to Center, the characters outside her 22 x 28 x 28 yd box summoned to her (43097), Fire Bomb
/// thrown at each bomb 100 ms apart, and 11 s later each bomb's Fire Bomb damage. Every 90 s (10 s first) SAY_SUMMON_HATCHER
/// and two hatchers on the sides not yet hatched; every 8 s Flame Breath at a random target; out of the room (z <= 12) she
/// evades. Deviations: Fire Bomb's channel (42621, refused: its PERIODIC_DUMMY) is carried as its stun - she holds still
/// and swings at nothing for the 11 s; Summon All Players' dummy (43096, refused: its target filter) is carried - each
/// character outside the box is the target of 43097 itself; Flame Breath (43140, refused) is carried - one hit of 4375-5625
/// fire on each character within 50 yd and her 30 degree arc (the reference's DamageDealt arc), no fire trail.
struct PortJanalai : LocalBossAI {
    enum : uint32_t { kFireWall=43113, kEnrage=44779, kSummonPlayers=43097, kTeleCenter=43098, kHatchAll=43144, kBerserk=45078,
                      kFireBombThrow=42628, kFireBombDamage=42630, kHatchEggAll=42471, kFlameBreath=43140,
                      kHatcher=23818, kEgg=23817, kHatchling=23598, kFireBomb=23920, kGroupEnrage=1, kGroupHatching=2,
                      kSayAggro=0, kSayFireBombs=1, kSaySummonHatcher=2, kSayAllEggs=3, kSayBerserk=4, kSayDeath=6 };
    static constexpr float kPos[4]={-33.93f,1149.27f,19.0f,0.0f};
    static constexpr float kWall[4][4]={{-10.13f,1149.27f,19,3.1415f},{-33.93f,1123.90f,19,0.5f*3.1415f},{-54.80f,1150.08f,19,0.0f},{-33.93f,1175.68f,19,1.5f*3.1415f}};
    static constexpr float kHatcherWay[2][5][3]={{{-87.46f,1170.09f,6.0f},{-74.41f,1154.75f,6.0f},{-52.74f,1153.32f,19.0f},{-33.37f,1172.46f,19.0f},{-33.09f,1203.87f,19.0f}},
                                                {{-86.57f,1132.85f,6.0f},{-73.94f,1146.00f,6.0f},{-52.29f,1146.51f,19.0f},{-33.57f,1125.72f,19.0f},{-34.29f,1095.22f,19.0f}}};
    bool bombing=false,breathing=false,sideHatched[2]{};ZaAqEvents ev;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        hatchAllEggs(true);
        bombing=false;breathing=false;sideHatched[0]=sideHatched[1]=false;ev.killAll();holdChase(false);setReactState(2);
        scheduleHealthCheck({35},[this]{talk(kSayAllEggs);stopMoving();nearTeleportTo(kPos[0],kPos[1],kPos[2],kPos[3]);doCastAOE(kHatchAll);});
        scheduleHealthCheck({20},[this]{if(!g.npcBuffPresent(me(),kEnrage))doCastSelf(kEnrage,true);ev.cancelGroup(kGroupEnrage);});
    }
    void justDied(uint64_t killer) override {talk(kSayDeath);ev.killAll();LocalBossAI::justDied(killer);}
    void justSummoned(LocalRealmNpc& s) override {
        if(s.entry==kHatchling)g.npcMovePoint(s,0,kHatcherWay[s.y>1150?0:1][3][0]+float(urand(0,3))-2.f,1150.f+float(urand(0,3))-2.f,kHatcherWay[s.y>1150?0:1][3][1]);
        LocalBossAI::justSummoned(s);
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayAggro);
        scheduleTimedEvent(30000,30000,[this]{startBombing();},20000,40000);
        scheduler.scheduleGroup(10000,kGroupHatching,[this](LocalTaskContext& c){
            if(sideHatched[0]&&sideHatched[1])return;
            talk(kSaySummonHatcher);
            const auto spawn=[this](int side){summon(kHatcher,kHatcherWay[side][0][0],kHatcherWay[side][0][1],kHatcherWay[side][0][2],0.f,kLocalSummonCorpseTimed,10000);};
            if(sideHatched[0]&&!sideHatched[1]){spawn(1);spawn(1);}
            else if(!sideHatched[0]&&sideHatched[1]){spawn(0);spawn(0);}
            else{spawn(0);spawn(1);}
            c.repeat(90000);
        });
        scheduleTimedEvent(8000,8000,[this]{
            if(const uint64_t target=selectTarget(Select::Random,0)){stopMoving();flameBreath(target);breathing=true;scheduler.schedule(2000,[this](LocalTaskContext&){breathing=false;});}
        },8000);
        ev.add(300000,[this]{doCastSelf(kEnrage,true);},kGroupEnrage);
        ev.add(600000,[this]{talk(kSayBerserk);doCastSelf(kBerserk);});
    }
    /// 43140 carried (see the deviation above).
    void flameBreath(uint64_t target) {
        float x,y,z;if(!unitPosition(target,x,y,z))return;
        me().orientation=std::atan2(y-me().y,x-me().x);
        for(auto* p:zaAqPlayers(me(),players(),50.f))if(zaAqInArc(me(),float(M_PI)/6.f,p->x,p->y))g.npcAuraDamage(me(),*p,kFlameBreath,4,4375+urand(0,1250),players(),false);
    }
    void setData(uint32_t index,uint32_t data) override {if(index==0&&data<2)sideHatched[data]=true;}
    void hatchAllEggs(bool resetEggs) {
        const auto eggs=creaturesWithEntryInRange(kEgg,100.f);
        if(eggs.empty())return;
        if(resetEggs) {
            for(auto* e:eggs)if(e->dead)e->respawnTimer=0.f;
            for(const auto id:std::vector<uint64_t>(summons))if(auto* m=g.npc(id);m&&m->entry==kHatchling&&!m->npcUnsummoned){g.npcUnsummon(*m,players());std::erase(summons,id);}
        } else doCastSelf(kHatchEggAll);
    }
    void startBombing() {
        talk(kSayFireBombs);
        stopMoving();nearTeleportTo(kPos[0],kPos[1],kPos[2],kPos[3]);
        holdChase(true);setReactState(0); // 42621's stun, carried
        for(uint8_t i=0;i<4;++i) {
            const uint8_t n=(i==0||i==2)?3:2;
            for(uint8_t j=0;j<n;++j) {
                auto* w=n==3?summon(kFireBomb,kWall[i][0],kWall[i][1]+5.f*(float(j)-1.f),kWall[i][2],kWall[i][3],kLocalSummonTimed,15000)
                            :summon(kFireBomb,kWall[i][0]-2.f+4.f*float(j),kWall[i][1],kWall[i][2],kWall[i][3],kLocalSummonTimed,15000);
                if(w)castSpellBy(*w,w->guid,kFireWall,true);
            }
        }
        for(int i=0;i<40;++i)doSpawnCreature(kFireBomb,float(int(urand(0,44))-22),float(int(urand(0,51))-25),0.f,0.f,kLocalSummonTimed,15000);
        bombing=true;
        doCastSelf(kTeleCenter);
        // 43096 carried: the characters outside the box (rotated with her facing) are each 43097's target.
        const float c=std::cos(me().orientation),s=std::sin(me().orientation);
        for(auto* p:zaAqPlayers(me(),players(),50000.f)) {
            const float dx=p->x-me().x,dy=p->y-me().y,lx=dx*c+dy*s,ly=-dx*s+dy*c;
            if(!(std::fabs(lx)<=22.f&&std::fabs(ly)<=28.f&&std::fabs(p->z-me().z)<=28.f))doCast(p->guid,kSummonPlayers,true);
        }
        uint32_t t=100;
        for(const auto id:summons)if(auto* b=g.npc(id);b&&b->entry==kFireBomb){ev.add(t,[this,id]{if(g.npc(id))doCast(id,kFireBombThrow,true);});t+=100;}
        ev.add(11000,[this]{
            for(const auto id:summons)if(auto* b=g.npc(id);b&&b->entry==kFireBomb&&!b->npcUnsummoned)castSpellBy(*b,b->guid,kFireBombDamage,true);
            bombing=false;holdChase(false);setReactState(2);
        });
    }
    void updateAI(uint32_t diff) override {
        ev.update(diff);
        if(engaged()&&me().z<=12.f){me().smartEvadeRequested=true;return;} // CheckEvadeIfOutOfCombatArea
        if(bombing){if(updateVictim())scheduler.update(diff);return;}
        LocalBossAI::updateAI(diff);
    }
};

// port 23818 npc_janalai_hatcher EasternKingdoms/ZulAman/boss_janalai.cpp
/// 4.1545 npc_janalai_hatcher: walks its side's way (the side from its y); at the fifth point it hatches every 5 s (1.5 s
/// first) one more egg than the time before while an egg is within 100 yd, then tells Jan'alai its side is done, turns to
/// the other side's third point and goes on; it never fights. Deviation: Hatch Eggs' SPELLVALUE_MAX_TARGETS is carried -
/// the nearest eggs, as many as the count, do what their SmartAI does on its hit (cast Summon Dragonhawk Hatchling 42493,
/// whose instakill ends the egg).
struct PortJanalaiHatcher : LocalCreatureAI {
    enum : uint32_t { kSummonHatchling=42493, kEgg=23817 };
    uint8_t side=0,waypoint=0;uint32_t repeatCount=1;bool hatching=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        scheduler.cancelAll();setReactState(0);
        side=me().y<1150?1:0;waypoint=0;repeatCount=1;hatching=false;
        movePoint(0,PortJanalai::kHatcherWay[side][0][0],PortJanalai::kHatcherWay[side][0][1],PortJanalai::kHatcherWay[side][0][2]);
    }
    void movementInform(uint32_t,uint32_t) override {
        if(waypoint==5) {
            hatching=true;
            scheduler.schedule(1500,[this](LocalTaskContext& c){
                auto eggs=creaturesWithEntryInRange(kEgg,100.f);std::erase_if(eggs,[](const LocalRealmNpc* e){return e->dead;});
                std::sort(eggs.begin(),eggs.end(),[this](const LocalRealmNpc* a,const LocalRealmNpc* b){return distance2(a->x,a->y,a->z,me().x,me().y,me().z)<distance2(b->x,b->y,b->z,me().x,me().y,me().z);});
                for(uint32_t k=0;k<eggs.size()&&k<repeatCount;++k)castSpellBy(*eggs[k],eggs[k]->guid,kSummonHatchling,true);
                ++repeatCount;
                if(findNearestCreature(kEgg,100.f)){c.repeat(5000);return;}
                if(auto* j=g.npc(me().npcSummoner))setDataOn(*j,0,side);
                side=side?0:1;hatching=false;waypoint=3;moveToWaypoint(waypoint);
            });
        } else {moveToWaypoint(waypoint);++waypoint;}
    }
    void moveToWaypoint(uint8_t wp) {
        if(hatching||wp>4)return;
        scheduler.schedule(100,[this,wp](LocalTaskContext&){movePoint(0,PortJanalai::kHatcherWay[side][wp][0],PortJanalai::kHatcherWay[side][wp][1],PortJanalai::kHatcherWay[side][wp][2]);});
    }
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
    void moveInLineOfSight(uint64_t) override {}
};

// port 23577 boss_halazzi EasternKingdoms/ZulAman/boss_halazzi.cpp
/// 4.1545 boss_halazzi: invincible until his third merge; 10 min Berserk; the lynx phase (Saber Lash with SAY_SABER at
/// 5-15 s, Frenzy at 20-35 s) until 75 / 50 / 25 % (by the merges made); the split - SAY_SPLIT, Transfigure, the Spirit
/// of the Lynx 3 s later, Earth Shock (a casting target) or Flame Shock every 10-15 s, the Corrupted Lightning Totem every
/// 20 s (12 s first, attacking his victim) - until 20 % (or the lynx's ACTION_MERGE); the merge - SAY_MERGE, the lynx
/// not attackable, each following the other, the lynx phase again within 6 yd (checked every 2 s); after the third the
/// totems go on in the lynx phase. Halazzi Transform's dummy from the lynx makes him the troll (24144). Deviations: the
/// lynx transforms (43145 / 43271 / 43272, refused - their triggered spells are not in the client's data) are carried as
/// the UpdateEntry alone; Saber Lash (43267, refused: its damage-sharing group) is carried - 47500-52500 physical shared
/// out among his victim and the characters within 5 yd of it; Transfigure (44054, refused) is carried - his health to
/// full (its 9999999 heal) and 4275-4725 nature on each character within 200 yd; AttackStart's refusal while merging is
/// his passive state.
struct PortHalazzi : LocalBossAI {
    enum : uint32_t { kFrenzy=43139, kFlameShock=43303, kEarthShock=43305, kSummonLynx=43143, kSummonTotem=43302, kBerserk=45078,
                      kTransformDummy=43615, kSaberLash=43267, kTransfigure=44054, kHalazzi=23577, kHalazziTroll=24144, kTotem=24224,
                      kGroupLynx=1, kGroupHuman=2, kGroupMerge=3, kGroupSplit=4,
                      kSayAggro=0, kSayKill=1, kSaySaber=2, kSaySplit=3, kSayMerge=4, kSayDeath=5 };
    enum Phase : uint8_t { None, Lynx, Human, Merge, Enrage };
    uint8_t transformCount=0;Phase phase=None;bool invincible=true;
    using LocalBossAI::LocalBossAI;
    void reset() override {updateEntry(kHalazzi);LocalBossAI::reset();transformCount=0;phase=None;invincible=true;setReactState(2);}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayAggro);
        scheduleTimedEvent(600000,600000,[this]{doCastSelf(kBerserk,true);},0,0,1);
        enterPhase(Lynx);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(invincible&&damage>=me().health)damage=me().health>1?me().health-1:0; // SetInvincibility
        LocalBossAI::damageTaken(attacker,damage);
        if(phase==Lynx){if(healthBelowPctDamaged(25u*(3u-std::min<uint32_t>(transformCount,3u)),damage))enterPhase(Human);}
        else if(phase==Human&&healthBelowPctDamaged(20,damage))enterPhase(Merge);
    }
    void spellHit(uint64_t,uint32_t spell) override {if(spell==kTransformDummy)updateEntry(kHalazziTroll);}
    void justSummoned(LocalRealmNpc& s) override {LocalBossAI::justSummoned(s);if(s.entry==kTotem&&victim())attackStart(s,victim());}
    /// 43267 carried (see the deviation above).
    void saberLash() {
        const uint64_t v=victim();float x,y,z;if(!v||!unitPosition(v,x,y,z))return;
        std::vector<LocalRealmPlayer*> hit;
        for(auto* p:zaAqPlayers(me(),players()))if(p->guid==v||distance2(p->x,p->y,p->z,x,y,z)<=25.f)hit.push_back(p);
        if(hit.empty())return;
        const uint32_t share=(47500+urand(0,5000))/uint32_t(hit.size());
        for(auto* p:hit)g.npcAuraDamage(me(),*p,kSaberLash,1,share,players(),false);
    }
    void enterPhase(Phase next) {
        phase=next;
        switch(next) {
            case Lynx:
                despawnSummons();
                if(transformCount)updateEntry(kHalazzi); // the lynx transforms carried as the entry alone
                setReactState(2);moveChase();
                scheduler.cancelGroup(kGroupMerge);
                scheduler.scheduleGroup(5000,15000,kGroupLynx,[this](LocalTaskContext& c){talk(kSaySaber);saberLash();c.repeat(5000,15000);})
                         .scheduleGroup(20000,35000,kGroupLynx,[this](LocalTaskContext& c){doCastSelf(kFrenzy);c.repeat(20000,35000);});
                break;
            case Human:
                talk(kSaySplit);
                // 44054 carried: his health to full, the nature damage on the characters within 200 yd.
                me().health=me().maxHealth;
                for(auto* p:zaAqPlayers(me(),players(),200.f))g.npcAuraDamage(me(),*p,kTransfigure,8,4275+urand(0,450),players(),false);
                scheduler.scheduleGroup(3000,kGroupSplit,[this](LocalTaskContext&){doCastSelf(kSummonLynx,true);});
                scheduler.cancelGroup(kGroupMerge);scheduler.cancelGroup(kGroupLynx);
                scheduler.scheduleGroup(10000,kGroupHuman,[this](LocalTaskContext& c){
                    if(const uint64_t t=selectTarget(Select::Random,0)) {
                        const auto* p=playerUnit(t);
                        doCast(t,p&&p->castingSpellId?kEarthShock:kFlameShock);
                    }
                    c.repeat(10000,15000);})
                         .scheduleGroup(12000,kGroupHuman,[this](LocalTaskContext& c){doCastSelf(kSummonTotem);c.repeat(20000);});
                break;
            case Merge:
                if(auto* lynx=instanceCreature(7)) {
                    talk(kSayMerge);
                    scheduler.cancelGroup(kGroupHuman);
                    g.npcSetUnitFlags(*lynx,kLocalUnitFlagNonAttackable,true);
                    moveFollowBy(*lynx,me().guid,0.f,0.f);
                    setReactState(0);moveFollow(lynx->guid,0.f,0.f);
                    ++transformCount;
                    const uint64_t lynxGuid=lynx->guid;
                    scheduler.scheduleGroup(2000,kGroupMerge,[this,lynxGuid](LocalTaskContext& c){
                        auto* l=g.npc(lynxGuid);if(!l)return;
                        if(distance2(l->x,l->y,l->z,me().x,me().y,me().z)>36.f){c.repeat(2000);return;}
                        enterPhase(Lynx);
                        if(transformCount==3) {
                            phase=Enrage;invincible=false;
                            scheduler.scheduleGroup(12000,kGroupLynx,[this](LocalTaskContext& c2){doCastSelf(kSummonTotem);c2.repeat(20000);});
                        }
                    });
                }
                break;
            default:break;
        }
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSayKill);}
    void doAction(int32_t action) override {if(action==0)enterPhase(Merge);}
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);talk(kSayDeath);}
};

// port 23574 boss_akilzon EasternKingdoms/ZulAman/boss_akilzon.cpp
/// 4.1545 boss_akilzon: Static Disruption every 10-18 s (10-20 s first) on a random target (else his victim); Gust of
/// Wind every 20-30 s on a random character but his victim unless the storm is within 5 s; Call Lightning on his victim
/// every 12-17 s (10-20 s first); every 60 s the Electrical Storm on a random character within 50 yd (none: he evades),
/// and when it runs out, his Static Disruption 3 s later and SAY_SUMMON with up to eight Soaring Eagles 5 s later around
/// random characters; 10 min SAY_ENRAGE and Berserk; the kill and death lines. Deviations: Static Disruption (43622,
/// refused: its TRIGGER_MISSILE) is carried as its missile 44008 cast at the target; the Electrical Storm (43648, refused,
/// with its aura script) is carried - he holds the channel 8 s (no stun, no lift on the character), each second the storm
/// hits the characters more than 10 yd from its target (44007's eye, refused) for 800 nature times the tick; the weather
/// (SetZoneWeather) is not run.
struct PortAkilzon : LocalBossAI {
    enum : uint32_t { kStaticDisruption=44008, kCallLightning=43661, kGustOfWind=43621, kElectricalStorm=43648, kBerserk=45078,
                      kStormDamage=43657, kSoaringEagle=24858, kGroupStatic=1, kGroupStorm=2,
                      kSayAggro=0, kSaySummon=1, kSayEnrage=3, kSayKill=4, kSayDeath=5 };
    uint64_t birds[8]{};uint64_t stormTarget=0;uint32_t stormTick=0,stormDueMs=0;bool storming=false;ZaAqEvents ev;
    using LocalBossAI::LocalBossAI;
    void reset() override {LocalBossAI::reset();stormTarget=0;storming=false;stormTick=0;ev.killAll();}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        scheduler.scheduleGroup(10000,20000,kGroupStatic,[this](LocalTaskContext& c){
            uint64_t t=selectTarget(Select::Random,0,0.f,false,false);if(!t)t=victim();
            if(t)staticDisruption(t);
            c.repeat(10000,18000);});
        scheduleTimedEvent(20000,30000,[this]{if(stormDueMs>5000)doCastRandomTarget(kGustOfWind,0,0.f,true,false,false);},20000,30000);
        scheduleTimedEvent(10000,20000,[this]{doCastVictim(kCallLightning);},12000,17000);
        stormDueMs=60000;
        scheduler.scheduleGroup(60000,kGroupStorm,[this](LocalTaskContext& c){
            const uint64_t t=selectTarget(Select::Random,0,50.f,true);
            if(!t){me().smartEvadeRequested=true;return;}
            startStorm(t);stormDueMs=60000;c.repeat();});
        ev.add(600000,[this]{talk(kSayEnrage);doCastSelf(kBerserk,true);});
        talk(kSayAggro);
    }
    /// 43622 carried: its missile 44008's 3500 nature on the target and the characters within 12 yd of it.
    void staticDisruption(uint64_t t) {
        float x,y,z;if(!unitPosition(t,x,y,z))return;
        me().orientation=std::atan2(y-me().y,x-me().x);
        for(auto* p:zaAqPlayers(me(),players()))if(p->guid==t||distance2(p->x,p->y,p->z,x,y,z)<=144.f)g.npcAuraDamage(me(),*p,kStaticDisruption,8,3500,players(),false);
    }
    /// 43648 carried (see the deviation above).
    void startStorm(uint64_t t) {
        storming=true;stormTarget=t;stormTick=0;stopMoving();
        for(uint32_t k=1;k<=8;++k)ev.add(1000*k,[this,k]{
            float x,y,z;if(!storming||!unitPosition(stormTarget,x,y,z))return;
            for(auto* p:zaAqPlayers(me(),players(),150.f))if(distance2(p->x,p->y,p->z,x,y,z)>100.f)g.npcAuraDamage(me(),*p,kStormDamage,8,800u*k,players(),false);
            if(k==8){storming=false;doAction(1);}
        });
    }
    void doAction(int32_t action) override {
        if(action!=1)return;
        scheduler.delayGroup(kGroupStatic,3000);
        ev.add(5000,[this]{summonEagles();});
        interruptNonMeleeSpells();
    }
    void summonEagles() {
        talk(kSaySummon);
        for(auto& b:birds) {
            if(auto* m=g.npc(b);m&&!m->dead&&!m->npcUnsummoned)continue;
            float x=me().x,y=me().y,z=me().z;
            if(const uint64_t t=selectTarget(Select::Random,0);t&&unitPosition(t,x,y,z)){x+=float(int(urand(0,20))-10);y+=float(int(urand(0,20))-10);z+=float(urand(16,20));if(z>95.f)z=95.f-float(urand(0,5));}
            if(auto* e=summon(kSoaringEagle,x,y,z,0.f,kLocalSummonCorpse,0)){if(victim()){addThreatOf(*e,victim());attackStart(*e,victim());}b=e->guid;}
        }
    }
    void addThreatOf(LocalRealmNpc& e,uint64_t target){if(auto* ai=g.ensureCreatureAI(e,players()))ai->addThreat(target,1);}
    void updateAI(uint32_t diff) override {
        ev.update(diff);
        if(stormDueMs)stormDueMs=stormDueMs>diff?stormDueMs-diff:0;
        if(storming){updateVictim();return;} // the channel holds the scheduler and the swing
        LocalBossAI::updateAI(diff);
    }
    void justDied(uint64_t killer) override {talk(kSayDeath);LocalBossAI::justDied(killer);ev.killAll();}
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSayKill);}
};

// port 24858 npc_akilzon_eagle EasternKingdoms/ZulAman/boss_akilzon.cpp
/// 4.1545 npc_akilzon_eagle: in combat with the zone; arrived, it flies to a point 10-15 yd above a random target (within
/// 10 yd of it, not above 95), and once its 5-10 s timer is out to the target itself (run speed 5) and swoops it on
/// arrival. Deviation: Eagle Swoop (44732, refused: its effect 149) is carried - 1721-2000 physical on the target.
struct PortSoaringEagle : LocalCreatureAI {
    enum : uint32_t { kEagleSwoop=44732 };
    uint32_t swoopTimer=0;bool arrived=true;uint64_t target=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {swoopTimer=urand(5000,10000);arrived=true;target=0;}
    void justEngagedWith(uint64_t) override {doZoneInCombat();}
    void moveInLineOfSight(uint64_t) override {}
    void movementInform(uint32_t,uint32_t) override {
        arrived=true;
        if(target){if(auto* p=playerUnit(target))g.npcAuraDamage(me(),*p,kEagleSwoop,1,1721+urand(0,279),players(),false);target=0;swoopTimer=urand(5000,10000);}
    }
    void updateAI(uint32_t diff) override {
        swoopTimer=swoopTimer>diff?swoopTimer-diff:0;
        if(!arrived)return;
        const uint64_t t=selectTarget(Select::Random,0);float x,y,z;if(!t||!unitPosition(t,x,y,z))return;
        if(swoopTimer){x+=float(int(urand(0,20))-10);y+=float(int(urand(0,20))-10);z+=float(urand(10,15));if(z>95.f)z=95.f-float(urand(0,5));}
        else {z+=2.f;target=t;}
        movePoint(0,x,y,z);arrived=false;
    }
};

// port 23863 boss_zuljin EasternKingdoms/ZulAman/boss_zuljin.cpp
/// 4.1545 boss_zuljin: SAY_INTRO and the four spirits (each with its spirit aura 1 s later) at his aggro, SAY_AGGRO 37 s
/// later; Whirlwind every 12-29 s, Grievous Throw at a random target within 100 yd every 7-23 s; 10 min Berserk. At 80 /
/// 60 / 40 / 20 % a phase: his events cancelled, passive, to the centre 1 s later; there the next spirit drains him (Spirit
/// Drain), his line, and 2 s later the shape (threat reset): the bear (Creeping Paralysis every 26-30 s, 8 s first), the
/// eagle (rooted, the Feather Vortices), the lynx (Claw Rage charges every 15-20 s, Lynx Rush with nine rushes 1 s apart
/// every 15-20 s; the vortices gone), the dragonhawk (Flame Whirl every 12-26 s, a Pillar of Fire on a random target every
/// 5-25 s, Flame Breath every 6-25 s). Deviations: Creeping Paralysis (43095, refused) is carried - its one trigger 6 s
/// later, 3923 nature (43437's damage; its stun is not run) on each character within 99 yd; Energy Storm (43983, refused)
/// is carried - in the eagle shape a character casting is zapped (Zap 43137 from him) at most once a second; Claw Rage's
/// aura (43149, refused with spell_claw_rage_aura) is carried - Claw Rage 43150 at the charged character every 0.5 s for
/// 6 s while it is a living character; Flame Breath (43215, refused) is carried - 1913-2587 fire on each character within
/// 15 yd in his 90 degree front; Overpower (on a dodge's combo point) is not run; the evade's despawn of his formation is
/// not run; the summons go at his death, not 3 s later.
struct PortZuljin : LocalBossAI {
    enum : uint32_t { kWhirlwind=17207, kGrievousThrow=43093, kCreepingParalysis=43095, kParalyzed=43437, kZap=43137, kSummonCyclone=43112,
                      kClawRageCharge=42583, kClawRageDamage=43150, kLynxRushHaste=43152, kLynxRushDamage=43153, kFlameWhirl=43213,
                      kFlameBreath=43215, kSummonPillar=43216, kSpiritAura=42466, kSpiritDrain=42542, kBerserk=45078,
                      kFeatherVortex=24136, kColumnOfFire=24187, kGroupLynx=1,
                      kSayIntro=0, kSayAggro=1, kSayFireBreath=6, kSayBerserk=7, kSayKill=8, kSayDeath=9 };
    struct Transform { uint8_t text; uint32_t spell, unaura, spirit; };
    static constexpr Transform kTransform[4]={{2,42594,17207,23878},{3,42606,42594,23880},{4,42607,42606,23877},{5,42608,42607,23879}};
    static constexpr float kSpirits[4][5]={{23877,147.87f,706.51f,45.11f,3.04f},{23879,88.95f,705.49f,45.11f,6.11f},{23878,137.23f,725.98f,45.11f,3.71f},{23880,104.29f,726.43f,45.11f,5.43f}};
    static constexpr float kCenter[3]={120.148811f,703.713684f,45.111477f};
    uint8_t nextPhase=0;uint64_t chargeTarget=0;bool energyStorm=false;std::map<uint64_t,uint32_t> zapped;ZaAqEvents ev;
    using LocalBossAI::LocalBossAI;
    void reset() override {LocalBossAI::reset();setCombatMovement(true);setReactState(2);ev.killAll();nextPhase=0;energyStorm=false;zapped.clear();chargeTarget=0;}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayIntro);
        for(const auto& s:kSpirits)if(auto* m=summon(uint32_t(s[0]),s[1],s[2],s[3],s[4],kLocalSummonDead,0)){const uint64_t id=m->guid;ev.add(1000,[this,id]{if(auto* sp=g.npc(id))castSpellBy(*sp,id,kSpiritAura);});}
        ev.add(37000,[this]{talk(kSayAggro);});
        scheduleTimedEvent(12000,29000,[this]{doCastAOE(kWhirlwind);},12000,29000);
        scheduleTimedEvent(7000,23000,[this]{doCastRandomTarget(kGrievousThrow,0,100.f);},7000,23000);
        ev.add(600000,[this]{doCastSelf(kBerserk,true);talk(kSayBerserk);});
        scheduleHealthCheck({80},[this]{
            enterPhase(0);
            scheduleTimedEvent(8000,8000,[this]{creepingParalysis();},26000,30000);
        });
        scheduleHealthCheck({60},[this]{enterPhase(1);});
        scheduleHealthCheck({40},[this]{
            enterPhase(2);
            energyStorm=false;
            for(const auto id:std::vector<uint64_t>(summons))if(auto* m=g.npc(id);m&&m->entry==kFeatherVortex&&!m->npcUnsummoned){g.npcUnsummon(*m,players());std::erase(summons,id);}
            scheduleTimedEvent(5000,5000,[this]{if(clawRageLeft)return;doCastRandomTarget(kClawRageCharge,0,0.f,true,false,true);},15000,20000);
            scheduleTimedEvent(14000,14000,[this]{
                if(clawRageLeft)return;
                doCastSelf(kLynxRushHaste);
                for(uint32_t k=0;k<=8;++k)ev.add(1000*k,[this]{doCastRandomTarget(kLynxRushDamage);},kGroupLynx);
            },15000,20000);
        });
        scheduleHealthCheck({20},[this]{
            ev.cancelGroup(kGroupLynx);
            enterPhase(3);
            scheduleTimedEvent(12000,26000,[this]{doCastSelf(kFlameWhirl);},12000,26000);
            scheduleTimedEvent(11000,42000,[this]{doCastRandomTarget(kSummonPillar);},5000,25000);
            scheduleTimedEvent(16000,26000,[this]{flameBreath();},6000,25000);
        });
    }
    /// 43095 carried: 43437's damage at its one trigger 6 s later.
    void creepingParalysis() {
        std::vector<uint64_t> hit;for(auto* p:zaAqPlayers(me(),players(),99.f))hit.push_back(p->guid);
        ev.add(6000,[this,hit]{for(const auto id:hit)if(auto* p=playerUnit(id);p&&!p->dead)g.npcAuraDamage(me(),*p,kParalyzed,8,3923,players(),false);});
    }
    /// 43215 carried.
    void flameBreath() {for(auto* p:zaAqPlayers(me(),players(),15.f))if(zaAqInArc(me(),float(M_PI)/2.f,p->x,p->y))g.npcAuraDamage(me(),*p,kFlameBreath,4,1913+urand(0,674),players(),false);}
    uint32_t clawRageLeft=0,clawRageTick=0;
    void spellHitTarget(uint64_t target,uint32_t spell) override {
        if(spell==kClawRageCharge&&target!=me().guid){chargeTarget=target;clawRageLeft=6000;clawRageTick=500;} // 43149 carried
    }
    void enterPhase(uint8_t next) {
        scheduler.cancelAll();
        setReactState(0);stopMoving();
        removeAurasDueToSpell(kTransform[next].unaura);
        ev.add(1000,[this]{movePoint(0,kCenter[0],kCenter[1],kCenter[2]);});
        nextPhase=next;
    }
    LocalRealmNpc* spirit(uint32_t e){for(const auto id:summons)if(auto* m=g.npc(id);m&&m->entry==e&&!m->npcUnsummoned)return m;return nullptr;}
    void movementInform(uint32_t,uint32_t id) override {
        if(id!=0)return;
        if(auto* s=spirit(kTransform[nextPhase].spirit)){castSpellBy(*s,me().guid,kSpiritDrain,false);me().orientation=std::atan2(s->y-me().y,s->x-me().x);}
        talk(kTransform[nextPhase].text);
        ev.add(2000,[this]{
            doCastSelf(kTransform[nextPhase].spell);
            resetAllThreat();
            if(nextPhase==1){setCombatMovement(false);energyStorm=true;doCastAOE(kSummonCyclone,true);me().orientation=me().spawnOrientation;}
            else{setReactState(2);setCombatMovement(true);moveChase();}
        });
    }
    void updateAI(uint32_t diff) override {
        ev.update(diff);
        if(clawRageLeft) {
            clawRageLeft=clawRageLeft>diff?clawRageLeft-diff:0;
            if(clawRageTick>diff)clawRageTick-=diff;
            else {
                clawRageTick=500;
                auto* p=playerUnit(chargeTarget);
                if(p&&!p->dead&&p->health)castSpell(chargeTarget,kClawRageDamage,false);else clawRageLeft=0;
            }
        }
        if(energyStorm) { // 43983 carried
            for(auto it=zapped.begin();it!=zapped.end();){if(it->second>diff){it->second-=diff;++it;}else it=zapped.erase(it);}
            for(auto* p:zaAqPlayers(me(),players(),99.f))if(p->castingSpellId&&!zapped.count(p->guid)){zapped[p->guid]=1000;castSpell(p->guid,kZap,true);}
        }
        LocalBossAI::updateAI(diff);
    }
    void killedUnit(uint64_t) override {talk(kSayKill);}
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);talk(kSayDeath);ev.killAll();}
};

// port 24136 npc_zuljin_vortex EasternKingdoms/ZulAman/boss_zuljin.cpp
/// 4.1545 npc_zuljin_vortex: Cyclone's passive and visual, not selectable, in combat with the zone; it chases a random
/// character within 80 yd of Zul'jin (its threat 10000000) and turns to another once that one is in its melee range.
struct PortFeatherVortex : LocalCreatureAI {
    enum : uint32_t { kCyclonePassive=43120, kCycloneVisual=43119 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        doCastSelf(kCyclonePassive,true);doCastSelf(kCycloneVisual,true);
        setUnitFlag(kLocalUnitFlagNotSelectable,true);doZoneInCombat();changeToNewPlayer();
    }
    void changeToNewPlayer() {
        resetAllThreat();
        auto* z=g.npc(me().npcSummoner);if(!z)return;
        if(auto* ai=g.ensureCreatureAI(*z,players()))if(const uint64_t t=ai->selectTarget(Select::Random,0,80.f,true))addThreat(t,10000000);
    }
    void updateAI(uint32_t) override {updateVictim();if(victim()&&withinMeleeRange(victim()))changeToNewPlayer();}
};

// ================================================================ Ahn'Qiraj Temple
// port 15511 boss_kri Kalimdor/TempleOfAhnQiraj/boss_bug_trio.cpp
// port 15544 boss_vem Kalimdor/TempleOfAhnQiraj/boss_bug_trio.cpp
// port 15543 boss_yauj Kalimdor/TempleOfAhnQiraj/boss_bug_trio.cpp
/// 4.1545 boss_bug_trio: one aggro brings the other two; an evade evades them (or respawns the dead); within 10 yd of
/// the reset point they evade; Vem walks his path 876030. A bug's killing blow while fewer than two have died is taken:
/// it goes passive and dying (no damage but its own), and the living others run to it (ACTION_CONSUME: passive, their
/// events 6 s later); arrived, each heals fully (Full Heal), resets its threat, makes the dying one cast Bloody Death and
/// fights again 2 s later. A bug's death before the third (DATA_BUG_TRIO_DEATH) is not lootable: its last spell (Kri's
/// Summon Poison Cloud, Vem's Vengeance, Yauj's ten Yauj Broods in combat with the zone), EMOTE_DEVOURED, gone 3 s later;
/// the third is the boss's death. Kri: Cleave 7-18 s, Toxic Volley 8-17 s, Thrash 7-16 s. Vem: Charge at a random
/// character outside his melee range and not his victim (15-27 s), Knock Away 10-24 s, Knockdown 10-23 s. Yauj: Great
/// Heal every 12.1 s (on herself at 93 % or less, else the friend missing the most), Fear with a threat reset every
/// 20.6 s (12 s first), Ravage 10-15 s (1.2 s retry). Deviations: DATA_BUG_TRIO_DEATH is counted by the port (per
/// instance, as the instance script's counter); Vengeance (25790, refused: its target filter to the bugs) is not cast -
/// neither at Vem's death nor when he is the last, so no haste, damage or scale from it; Yauj's Dispel (25808, refused:
/// its effect) is not cast; spell_vem_knockback's -80 % threat is applied on his Knock Away's victim; the run speeds
/// (15/7, 45/7) are not set.
struct PortBugTrio : LocalBossAI {
    enum : uint32_t { kBloodyDeath=25770, kFullHeal=17683, kCleave=26350, kThrash=3391, kToxicVolley=25812, kPoisonCloud=26590,
                      kCharge=26561, kKnockback=18670, kKnockdown=19128, kHeal=25807, kFear=26580, kRavage=3242, kYaujBrood=15621,
                      kKri=15511, kVem=15544, kYauj=15543, kDataKri=10, kDataVem=11, kDataYauj=12, kActionConsume=0, kActionExplode=1,
                      kEmoteDevoured=0, kVemPath=876030 };
    static inline std::map<uint32_t,uint32_t> deathCount,dyingIndex; // per instance
    bool dying=false,eating=false,lastDeath=false;
    using LocalBossAI::LocalBossAI;
    uint32_t& deaths(){return deathCount[me().instanceId];}
    LocalRealmNpc* other(uint32_t index){auto* m=instanceCreature(index);return m&&m->guid!=me().guid?m:nullptr;}
    uint32_t ownIndex() const {return entry==kVem?kDataVem:entry==kKri?kDataKri:kDataYauj;}
    bool checkInRoom() {
        if(std::hypot(me().x+8582.f,me().y-2047.f)<=10.f){me().smartEvadeRequested=true;return false;}
        return true;
    }
    void engageTrio(uint64_t who) {
        LocalBossAI::justEngagedWith(who);
        for(const uint32_t i:{kDataVem,kDataKri,kDataYauj})if(auto* m=other(i);m&&!m->dead&&!creatureEngaged(*m))attackStart(*m,who);
    }
    void enterEvadeMode() override {
        LocalBossAI::enterEvadeMode();
        for(const uint32_t i:{kDataVem,kDataKri,kDataYauj})if(auto* m=other(i)){if(!m->dead){if(creatureEngaged(*m))enterEvadeModeOf(*m);}else m->respawnTimer=0.f;}
    }
    void doAction(int32_t action) override {
        if(action==kActionConsume&&!dying){eating=true;setReactState(0);scheduler.delayAll(6000);}
        if(action==kActionExplode&&dying){doCastSelf(kBloodyDeath);dying=false;}
    }
    void movementInform(uint32_t,uint32_t id) override {
        if(id!=0||!eating)return;
        stopMoving();
        doCastSelf(kFullHeal,true);
        resetAllThreat();
        if(auto* d=instanceCreature(dyingIndex[me().instanceId]))doActionOf(*d,kActionExplode);
        scheduler.schedule(2000,[this](LocalTaskContext&){setReactState(2);eating=false;moveChase();});
    }
    void reset() override {
        LocalBossAI::reset();
        scheduler.cancelAll();dying=false;eating=false;lastDeath=false;setReactState(2);
        dyingIndex[me().instanceId]=0;deaths()=0;
        if(entry==kVem)moveWaypoint(kVemPath,true);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim()||!checkInRoom())return;
        scheduler.update(diff);
        if(!dying&&!eating)doMeleeAttackIfReady();
    }
    void damageTaken(uint64_t who,uint32_t& damage) override {
        if(dying&&who!=me().guid)damage=0;
        if(healthBelowPctDamaged(0,damage)&&deaths()<2&&!dying) {
            damage=0;
            if(eating)return;
            scheduler.cancelAll();setReactState(0);dying=true;
            dyingIndex[me().instanceId]=ownIndex();
            for(const uint32_t i:{kDataVem,kDataKri,kDataYauj})if(auto* m=other(i);m&&!m->dead) {
                doActionOf(*m,kActionConsume);
                const float a=std::atan2(m->y-me().y,m->x-me().x),r=ownReach()+unitReach(m->guid);
                g.npcMovePoint(*m,0,me().x+r*std::cos(a),me().y+r*std::sin(a),me().z); // GetRandomContactPoint
            }
        }
    }
    void finalSpell() {
        switch(entry) {
            case kKri:doCastSelf(kPoisonCloud,true);break;
            case kVem:break; // Vengeance 25790 refused (see the deviation)
            case kYauj:
                for(int i=0;i<10;++i){const float a=float(urand(0,628))/100.f,r=ownReach();if(auto* s=summon(kYaujBrood,me().x+r*std::cos(a),me().y+r*std::sin(a),me().z,0.f,kLocalSummonCorpseTimed,0))doZoneInCombat(s);}
                break;
            default:break;
        }
    }
    bool lootAllowed() override {return lastDeath;}
    void justDied(uint64_t killer) override {
        ++deaths();
        lastDeath=deaths()>=3;
        if(!lastDeath) {
            finalSpell();
            talk(kEmoteDevoured);
            despawnIn(3000);
            return;
        }
        LocalBossAI::justDied(killer);
    }
    void despawnIn(uint32_t ms){me().npcDespawnPending=true;me().npcDespawnDelayMs=ms;me().npcDespawnRespawnSeconds=0;} // DespawnOrUnsummon(3s)
};
struct PortKri : PortBugTrio {
    using PortBugTrio::PortBugTrio;
    void justEngagedWith(uint64_t who) override {
        engageTrio(who);
        scheduler.schedule(7000,18000,[this](LocalTaskContext& c){doCastVictim(kCleave);c.repeat();})
                 .schedule(8000,17000,[this](LocalTaskContext& c){doCastVictim(kToxicVolley);c.repeat();})
                 .schedule(7000,16000,[this](LocalTaskContext& c){doCastVictim(kThrash);c.repeat();});
    }
};
struct PortVem : PortBugTrio {
    using PortBugTrio::PortBugTrio;
    void justEngagedWith(uint64_t who) override {
        engageTrio(who);
        scheduler.schedule(15000,27000,[this](LocalTaskContext& c){
            std::vector<uint64_t> list;
            for(const auto& e:me().threat)if(e.guid&&playerUnit(e.guid)&&e.guid!=victim()&&!withinMeleeRange(e.guid)&&withinLOS(e.guid))list.push_back(e.guid);
            if(!list.empty())doCast(list[urand(0,uint32_t(list.size()-1))],kCharge);
            c.repeat();})
                 .schedule(10000,24000,[this](LocalTaskContext& c){const uint64_t v=victim();if(doCastVictim(kKnockback)&&v)modifyThreatByPercent(v,-80);c.repeat();})
                 .schedule(10000,23000,[this](LocalTaskContext& c){doCastVictim(kKnockdown);c.repeat();});
    }
};
struct PortYauj : PortBugTrio {
    using PortBugTrio::PortBugTrio;
    void justEngagedWith(uint64_t who) override {
        engageTrio(who);
        scheduler.schedule(12100,[this](LocalTaskContext& c){
            if(uint64_t(me().health)*100ull<=uint64_t(me().maxHealth)*93ull)doCastSelf(kHeal);
            else if(auto* f=doSelectLowestHpFriendly(100.f))doCast(f->guid,kHeal);
            c.repeat();})
                 .schedule(12000,[this](LocalTaskContext& c){doCastAOE(kFear);resetAllThreat();c.repeat(20600);})
                 .schedule(11000,14500,[this](LocalTaskContext& c){if(doCastVictim(kRavage))c.repeat(10000,15000);else c.repeat(1200);});
    }
};

// port 15299 boss_viscidus Kalimdor/TempleOfAhnQiraj/boss_viscidus.cpp
/// 4.1545 boss_viscidus: within 10 yd of the reset point he evades; below 5 % he takes no damage. Frost spells on him count
/// - 100 EMOTE_SLOW (Viscidus Slowed), 150 EMOTE_FREEZE (Slowed More), 200 EMOTE_FROZEN: frozen for 15 s, when his direct
/// hits count - 50 EMOTE_CRACK, 100 EMOTE_SHATTER, and at 150 a melee hit shatters him (at 5 % or less it kills him):
/// EMOTE_EXPLODE, passive, a glob for each 5 % of his health 2.5 s later, and 0.5 s later invisible, at 1 % health, his
/// threat reset, at the room's centre. A glob that reaches the centre rejoins him: the first returns him, each one 5 % of
/// his health; all gone, the frost phase again with his spells. Poison Bolt Volley 10-15 s, Poison Shock 7-12 s, a Toxic
/// Slime at a random target 15-20 s. Deviations: Viscidus Freeze (25937, refused: its PROC_TRIGGER) is carried as his
/// stillness - no swing, no chase - for the 15 s; Viscidus Explode Trigger (25938, refused: its script) is carried - the
/// globs are his Summon Glob of Viscidus spells (25865-25884) cast in turn; Summon Toxic Slime (26584, refused: its
/// script, and 26577 is server-side) is carried - a Toxic Slime at the target's position; Rejoin Viscidus (25896,
/// refused) is carried as the glob's ACTION_REJOIN on him; the server-side spells (Viscidus Shrinks' 20 stacks, Invisible,
/// Viscidus Grows, Stun Self) are carried - the shrink count, the hidden state, a heal of 5 %, the passive state; a wand's
/// school, his combat distance and LowerPlayerDamageReq are not run; every damage on him counts as a direct hit.
struct PortViscidus : LocalBossAI {
    enum : uint32_t { kPoisonShock=25993, kPoisonboltVolley=25991, kSlowed=26034, kSlowedMore=26036, kGlobSpell=25865, kToxicSlime=15925,
                      kGlob=15667, kActionRejoin=100, kSlow=100, kSlowMore=150, kFreeze=200, kCrack=50, kShatter=100, kExplode=150,
                      kEmoteSlow=0, kEmoteFreeze=1, kEmoteFrozen=2, kEmoteCrack=3, kEmoteShatter=4, kEmoteExplode=5 };
    enum Phase : uint8_t { Frost=1, Melee=2, Glob=3 };
    static constexpr float kCenter[4]={-7992.36f,908.19f,-52.62f,1.68f};
    uint32_t hits=0,shrinks=0;Phase phase=Frost;bool frozen=false;uint32_t rejoined=0;
    using LocalBossAI::LocalBossAI;
    bool checkInRoom(){if(std::hypot(me().x+7992.f,me().y-1041.f)<=10.f){me().smartEvadeRequested=true;return false;}return true;}
    void reset() override {LocalBossAI::reset();softReset();shrinks=0;}
    void softReset() {hits=0;frozen=false;setReactState(2);holdChase(false);phase=Frost;setVisible(true);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(healthBelowPct(5))damage=0;
        if(!attacker||phase!=Melee)return;
        ++hits;
        const auto* p=playerUnit(attacker);
        if(p&&p->attackTarget==me().guid&&hits>=kExplode) {
            if(uint64_t(me().health)*100ull<=uint64_t(me().maxHealth)*5ull){g.npcKillSelf(me(),players());return;}
            talk(kEmoteExplode);
            setReactState(0);scheduler.cancelAll();
            phase=Glob;frozen=false;holdChase(true);interruptNonMeleeSpells();
            scheduler.schedule(2500,[this](LocalTaskContext&){
                const uint32_t globs=std::min<uint32_t>(20,uint32_t(uint64_t(me().health)*100ull/std::max<uint32_t>(1,me().maxHealth)/5ull));
                for(uint32_t i=0;i<globs;++i)doCastSelf(kGlobSpell+i,true); // 25938 carried
            }).schedule(3000,[this](LocalTaskContext&){
                setVisible(false);shrinks=20;
                me().health=std::max<uint32_t>(1,me().maxHealth/100);
                resetAllThreat();nearTeleportTo(kCenter[0],kCenter[1],kCenter[2],kCenter[3]);
            });
        }
        else if(hits==kShatter)talk(kEmoteShatter);
        else if(hits==kCrack)talk(kEmoteCrack);
    }
    void spellHit(uint64_t,uint32_t spell) override {
        const auto* d=g.content->spell(spell);
        if(!d||!(d->schoolMask&16)||phase!=Frost)return;
        ++hits;
        if(hits>=kFreeze) {
            hits=0;talk(kEmoteFrozen);phase=Melee;removeAurasDueToSpell(kSlowedMore);
            frozen=true;holdChase(true); // 25937 carried
            scheduler.schedule(15000,[this](LocalTaskContext&){hits=0;frozen=false;holdChase(false);phase=Frost;});
        } else if(hits==kSlowMore){talk(kEmoteFreeze);removeAurasDueToSpell(kSlowed);doCastSelf(kSlowedMore);}
        else if(hits==kSlow){talk(kEmoteSlow);doCastSelf(kSlowed);}
    }
    void doAction(int32_t action) override {if(action==int32_t(kActionRejoin)&&shrinks)--shrinks;}
    void setData(uint32_t type,uint32_t data) override {if(type==kActionRejoin)rejoined=data;}
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t killer) override {
        if(s.entry!=kGlob)return;
        if(killer==s.guid||rejoined==uint32_t(s.guid)) {
            if(phase==Glob){phase=Frost;setVisible(true);holdChase(false);}
            me().health=uint32_t(std::min<uint64_t>(me().maxHealth,uint64_t(me().health)+me().maxHealth/20)); // Viscidus Grows
        }
        const bool any=std::any_of(summons.begin(),summons.end(),[&](uint64_t id){const auto* m=g.npc(id);return m&&m->guid!=s.guid&&m->entry==kGlob&&!m->dead&&!m->npcUnsummoned;});
        if(!any){softReset();initSpells();}
    }
    void justEngagedWith(uint64_t who) override {LocalBossAI::justEngagedWith(who);initSpells();}
    void initSpells() {
        scheduler.schedule(15000,20000,[this](LocalTaskContext& c){toxicSlime();c.repeat(15000,20000);})
                 .schedule(10000,15000,[this](LocalTaskContext& c){doCastSelf(kPoisonboltVolley);c.repeat(10000,15000);})
                 .schedule(7000,12000,[this](LocalTaskContext& c){doCastSelf(kPoisonShock);c.repeat(7000,12000);});
    }
    /// 26584 carried.
    void toxicSlime(){const uint64_t t=selectTarget(Select::Random,0,0.f,true);float x,y,z;if(t&&unitPosition(t,x,y,z))summon(kToxicSlime,x,y,z,0.f,kLocalSummonTimed,60000);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim()||!checkInRoom())return;
        scheduler.update(diff);
        if(phase!=Glob&&!frozen&&me().npcReactState==2&&!casting())doMeleeAttackIfReady();
    }
};

// port 15667 boss_glob_of_viscidus Kalimdor/TempleOfAhnQiraj/boss_viscidus.cpp
/// 4.1545 boss_glob_of_viscidus: passive, in combat with the zone; 2.4 s after it appears it moves to the room's centre,
/// where it rejoins Viscidus and kills itself. Deviations: Rejoin Viscidus (25896, refused) is carried as Viscidus'
/// ACTION_REJOIN; the run speed's rise each second is not set.
struct PortGlobOfViscidus : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {setReactState(0);setInCombatWithZone();scheduler.cancelAll();
        scheduler.schedule(2400,[this](LocalTaskContext&){movePoint(1,PortViscidus::kCenter[0],PortViscidus::kCenter[1],PortViscidus::kCenter[2]);});}
    void reset() override {setReactState(0);}
    void movementInform(uint32_t,uint32_t id) override {
        if(id!=1)return;
        if(auto* v=instanceCreature(5)){doActionOf(*v,int32_t(PortViscidus::kActionRejoin));setDataOn(*v,PortViscidus::kActionRejoin,uint32_t(me().guid));}
        g.npcKillSelf(me(),players());
    }
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
};

// port 15925 npc_toxic_slime Kalimdor/TempleOfAhnQiraj/boss_viscidus.cpp
/// 4.1545 npc_toxic_slime: passive, rooted, Toxin on itself; Viscidus takes it among his summons.
struct PortToxicSlime : LocalCreatureAI {
    enum : uint32_t { kToxin=26575 };
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {
        setReactState(0);setCombatMovement(false);doCastSelf(kToxin);
        if(auto* v=instanceCreature(5);v&&v->guid!=me().npcSummoner)if(auto* ai=g.ensureCreatureAI(*v,players());ai&&ai->entry==v->entry)ai->justSummoned(me());
    }
    void reset() override {setReactState(0);}
};

// port 15276 boss_veklor Kalimdor/TempleOfAhnQiraj/boss_twinemperors.cpp
// port 15275 boss_veknilash Kalimdor/TempleOfAhnQiraj/boss_twinemperors.cpp
/// 4.1545 boss_twinemperorsAI: the damage of anything but the twins carried to the other twin by its share of health
/// (Twin Empathy); an evade evades the twin; a death kills the twin; one aggro brings the other; their intro (from
/// at_twin_emperors: the lines over 33 s); 15 min Frenzy (Vek'lor, EMOTE_ENRAGE) or Berserk; Heal Brother every 3.6 s when
/// the twin is within 60 yd; after a teleport (ACTION_AFTER_TELEPORT) the threat reset, passive, the visual, the events
/// 2.3 s later and 2 s later the nearest target with 2000 threat. Vek'nilash: Uppercut at a random character in his reach
/// (14 s, 4-15 s), Unbalancing Strike (12 s, 8-20 s), Mutate Bug (16 s, 10-20 s). Vek'lor (no melee): Shadow Bolt every
/// 2.5 s (4 s first, chasing a victim beyond 45 yd), Blizzard at a random target within 45 yd (10-15 s, 10-24 s), Arcane
/// Burst with a character within 5 yd (1 s, 7-12 s), Twin Teleport (30 s, 30-40 s: the two swap places, rooted until
/// their after-teleport), Explode Bug (5 s, 4.5-10 s). Deviations: Twin Empathy (1177, refused) is carried on the twin's
/// health, never below 1 (a twin's death is its own); Heal Brother (7393, refused) is carried - 30000 health to the twin
/// and to itself; Mutate Bug (802, refused with its target filter) is carried - a random Qiraji Scarab or Scorpion within
/// 25 yd not yet mutated or exploding turns hostile (faction 16), aggressive, in combat with the zone, with Virulent Poison
/// Proc (the mutation's growth and haste are not shown); Explode Bug (804, refused) is carried - such a bug within 40 yd
/// turns hostile and casts Explode (26059) on itself 3 s later; Vek'lor's chase stops at his victim, not at 45 yd; the
/// kneeling stand state, the emotes and the equipment load are not run.
struct PortTwinEmperor : LocalBossAI {
    enum : uint32_t { kTwinTeleport1=800, kTwinTeleportVisual=26638, kShadowBolt=26006, kBlizzard=26607, kFrenzy=27897, kArcaneBurst=568,
                      kTwinTeleport0=799, kUppercut=26007, kUnbalancingStrike=26613, kBerserk=27680, kVirulentPoison=22413, kExplode=26059,
                      kScarab=15316, kScorpion=15317, kVeklor=15276, kVeknilash=15275, kGroupIntro=1,
                      kActionStartIntro=0, kActionCancelIntro=1, kActionAfterTeleport=2,
                      kSayIntro0=0, kSayIntro1=1, kSayIntro2=2, kSayKill=3, kSayDeath=4, kEmoteEnrage=5 };
    static inline std::set<uint64_t> bugsUsed;
    bool introDone=false;
    using LocalBossAI::LocalBossAI;
    bool iAmVeklor() const {return entry==kVeklor;}
    LocalRealmNpc* twin(){return instanceCreature(iAmVeklor()?16:15);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(!attacker)return;
        if(const auto* a=creatureUnit(attacker);a&&(a->entry==kVeklor||a->entry==kVeknilash))return;
        if(auto* t=twin();t&&!t->dead&&me().maxHealth) { // 1177 carried
            const int64_t dmg=int64_t(double(damage)/double(me().maxHealth)*double(t->maxHealth));
            t->health=uint32_t(std::max<int64_t>(1,int64_t(t->health)-dmg));
        }
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSayKill);}
    void enterEvadeMode() override {LocalBossAI::enterEvadeMode();if(auto* t=twin();t&&!t->dead&&creatureEngaged(*t))enterEvadeModeOf(*t);}
    void justDied(uint64_t killer) override {if(auto* t=twin();t&&!t->dead)g.npcKillSelf(*t,players());talk(kSayDeath);LocalBossAI::justDied(killer);}
    void doAction(int32_t action) override {
        if(action==kActionCancelIntro){introDone=true;scheduler.cancelGroup(kGroupIntro);return;}
        if(action==kActionAfterTeleport) {
            resetAllThreat();setReactState(0);doCastSelf(kTwinTeleportVisual,true);
            scheduler.delayAll(2300);
            scheduler.schedule(2000,[this](LocalTaskContext&){
                setReactState(2);holdChase(false);
                if(const uint64_t v=selectTarget(Select::MinDistance,0)){addThreat(v,2000);attackStart(me(),v);}
            });
        }
        if(action!=kActionStartIntro)return;
        if(iAmVeklor())
            scheduler.scheduleGroup(12000,kGroupIntro,[this](LocalTaskContext&){talk(kSayIntro0);})
                     .scheduleGroup(20000,kGroupIntro,[this](LocalTaskContext&){talk(kSayIntro1);})
                     .scheduleGroup(30000,kGroupIntro,[this](LocalTaskContext&){me().orientation=2.241519f;talk(kSayIntro2);})
                     .scheduleGroup(33000,kGroupIntro,[this](LocalTaskContext&){introDone=true;});
        else
            scheduler.scheduleGroup(17000,kGroupIntro,[this](LocalTaskContext&){talk(kSayIntro0);})
                     .scheduleGroup(23000,kGroupIntro,[this](LocalTaskContext&){talk(kSayIntro1);})
                     .scheduleGroup(32000,kGroupIntro,[this](LocalTaskContext&){me().orientation=1.144451f;talk(kSayIntro2);})
                     .scheduleGroup(33000,kGroupIntro,[this](LocalTaskContext&){introDone=true;});
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        if(!introDone){doAction(kActionCancelIntro);if(auto* t=twin())doActionOf(*t,kActionCancelIntro);}
        if(auto* t=twin();t&&!t->dead&&!creatureEngaged(*t))attackStart(*t,who);
        scheduler.schedule(900000,[this](LocalTaskContext&){if(iAmVeklor()){doCastSelf(kFrenzy,true);talk(kEmoteEnrage);}else doCastSelf(kBerserk,true);})
                 .schedule(3600,[this](LocalTaskContext& c){
                     if(auto* t=twin();t&&!t->dead&&withinDist(t->guid,60.f)) { // 7393 carried
                         t->health=uint32_t(std::min<uint64_t>(t->maxHealth,uint64_t(t->health)+30000u));
                         me().health=uint32_t(std::min<uint64_t>(me().maxHealth,uint64_t(me().health)+30000u));
                     }
                     c.repeat();});
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim()&&introDone)return;
        scheduler.update(diff);
        if(!iAmVeklor()&&victim())doMeleeAttackIfReady();
    }
    /// 802 / 804 carried: a Qiraji Scarab or Scorpion within the range, not mutated or exploding yet.
    LocalRealmNpc* pickBug(float range) {
        std::vector<LocalRealmNpc*> list;
        for(const uint32_t e:{uint32_t(kScarab),uint32_t(kScorpion)})for(auto* m:creaturesWithEntryInRange(e,range))if(!m->dead&&!bugsUsed.count(m->guid))list.push_back(m);
        if(list.empty())return nullptr;
        auto* m=list[urand(0,uint32_t(list.size()-1))];bugsUsed.insert(m->guid);
        m->npcFactionOverride=16;m->npcReactState=2;doZoneInCombat(m);
        return m;
    }
};
struct PortVeknilash : PortTwinEmperor {
    using PortTwinEmperor::PortTwinEmperor;
    void justEngagedWith(uint64_t who) override {
        PortTwinEmperor::justEngagedWith(who);
        scheduler.schedule(14000,[this](LocalTaskContext& c){doCastRandomTarget(kUppercut,0,ownReach()+5.f,true);c.repeat(4000,15000);})
                 .schedule(12000,[this](LocalTaskContext& c){doCastVictim(kUnbalancingStrike);c.repeat(8000,20000);})
                 .schedule(16000,[this](LocalTaskContext& c){if(auto* b=pickBug(25.f))castSpellBy(*b,b->guid,kVirulentPoison,true);c.repeat(10000,20000);});
    }
};
struct PortVeklor : PortTwinEmperor {
    using PortTwinEmperor::PortTwinEmperor;
    void justEngagedWith(uint64_t who) override {
        PortTwinEmperor::justEngagedWith(who);
        scheduler.schedule(4000,[this](LocalTaskContext& c){
            if(const uint64_t v=victim()){if(!withinDist(v,45.f))moveChase();else stopMoving();}
            doCastVictim(kShadowBolt);c.repeat(2500);})
                 .schedule(10000,15000,[this](LocalTaskContext& c){doCastRandomTarget(kBlizzard,0,45.f);c.repeat(10000,24000);})
                 .schedule(1000,[this](LocalTaskContext& c){if(selectNearbyPlayer(5.f))doCastAOE(kArcaneBurst);c.repeat(7000,12000);})
                 .schedule(30000,[this](LocalTaskContext& c){doCastSelf(kTwinTeleport0);teleportTwins();c.repeat(30000,40000);})
                 .schedule(5000,[this](LocalTaskContext& c){
                     if(auto* b=pickBug(40.f)){const uint64_t id=b->guid;scheduler.schedule(3000,[this,id](LocalTaskContext&){if(auto* m=g.npc(id);m&&!m->dead)castSpellBy(*m,id,kExplode,true);});}
                     c.repeat(4500,10000);});
    }
    /// The SpellHit of Twin Teleport (799) on Vek'lor.
    void teleportTwins() {
        auto* v=twin();if(!v||v->dead)return;
        doCastSelf(kTwinTeleport1,true);holdChase(true);
        const float x=me().x,y=me().y,z=me().z,o=me().orientation;
        nearTeleportTo(v->x,v->y,v->z,v->orientation);
        castSpellBy(*v,v->guid,kTwinTeleport1,true);v->npcCombatMove=false;g.npcMoveIdle(*v);
        v->x=x;v->y=y;v->z=z;v->orientation=o;
        doActionOf(*v,kActionAfterTeleport);
        doAction(kActionAfterTeleport);
    }
};

// port 15589 boss_eye_of_cthun Kalimdor/TempleOfAhnQiraj/boss_cthun.cpp
/// 4.1545 boss_eye_of_cthun (rooted): a character in line of sight within 90 yd above z 100 draws him; Eye Beam at the
/// first target three times 3 s apart, then at a random character every 3 s (its angle kept); a Claw Tentacle at a
/// random character every 8 s; every 45 s the next of his five eye tentacle groups; at 46 s the beam phase stops, Freeze
/// Anim, and 1 s later the red glow, facing the kept angle, and 3 s later Dark Glare each second for 35 ticks turning
/// pi/35 a tick (either way), then the beam phase again. His killing blow is taken: not selectable, his events gone,
/// C'Thun's phase two 3 s later. Deviations: Dark Glare (26029, refused: its target filter) is carried - 43750-56250
/// shadow on each character within 100 yd in front of him and within 2.5 yd of his line; at his end his health stays at
/// 1 and he is hidden (the realm's death would end the boss's state).
struct PortEyeOfCthun : LocalBossAI {
    enum : uint32_t { kFreezeAnim=16245, kGreenBeam=26134, kDarkGlare=26029, kRedColoration=22518, kClawTentacle=15725, kPortal=15896,
                      kGroupBeam=1, kActionSpawnEyeTentacles=1, kActionPhaseTwo=1, kDataCthun=9 };
    uint32_t glareTick=0,eyeTentacleCounter=0,beamRepeats=0;float glareAngle=0.f;bool clockwise=false,ended=false;uint64_t beamTarget=0;ZaAqEvents ev;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        glareTick=0;glareAngle=0.f;clockwise=false;eyeTentacleCounter=0;ended=false;ev.killAll();
        setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,false);setVisible(true);setCombatMovement(false);
        if(auto* p=findNearestCreature(kPortal,10.f))p->npcReactState=0;
        LocalBossAI::reset();
    }
    void justEngagedWith(uint64_t who) override {scheduleTask(true);LocalBossAI::justEngagedWith(who);beamTarget=who;}
    void moveInLineOfSight(uint64_t who) override {
        const auto* p=playerUnit(who);
        if(p&&!engaged()&&withinLOS(who)&&std::hypot(p->x-me().x,p->y-me().y)<=90.f&&p->z>100.f)attackStart(me(),who);
    }
    void doAction(int32_t action) override {
        if(action!=kActionSpawnEyeTentacles)return;
        summonCreatureGroup(eyeTentacleCounter);
        if(++eyeTentacleCounter>=5)eyeTentacleCounter=0;
    }
    void justSummoned(LocalRealmNpc& s) override {
        LocalBossAI::justSummoned(s);
        if(auto* c=instanceCreature(kDataCthun))if(auto* ai=g.ensureCreatureAI(*c,players());ai&&ai->entry==c->entry)ai->justSummoned(s);
    }
    void scheduleTask(bool onEngage) {
        beamRepeats=0;
        scheduler.scheduleGroup(3000,kGroupBeam,[this,onEngage](LocalTaskContext& c){
            if(beamRepeats<3&&onEngage){++beamRepeats;if(beamTarget)doCast(beamTarget,kGreenBeam);c.repeat();return;}
            scheduler.scheduleGroup(5000,kGroupBeam,[this](LocalTaskContext& c2){
                if(const uint64_t t=selectTarget(Select::Random,0,0.f,true)){doCast(t,kGreenBeam);glareAngle=angleTo(t);}
                c2.repeat(3000);});
        }).scheduleGroup(8000,kGroupBeam,[this](LocalTaskContext& c){
            if(const uint64_t t=selectTarget(Select::Random,0,0.f,true)){float x,y,z;if(unitPosition(t,x,y,z))if(auto* m=summon(kClawTentacle,x,y,z,0.f,kLocalSummonCorpseTimed,5000))attackStart(*m,t);}
            c.repeat();
        }).scheduleGroup(45000,kGroupBeam,[this](LocalTaskContext& c){doAction(kActionSpawnEyeTentacles);c.repeat();})
          .schedule(46000,[this](LocalTaskContext&){
            scheduler.cancelGroup(kGroupBeam);
            stopMoving();setReactState(0);interruptNonMeleeSpells();
            doCastSelf(kFreezeAnim,true);
            scheduler.schedule(1000,[this](LocalTaskContext&){
                glareTick=0;clockwise=urand(0,1)==1;
                doCastSelf(kRedColoration,true);stopMoving();me().orientation=glareAngle;
                scheduler.schedule(3000,[this](LocalTaskContext& t){
                    const float a=clockwise?glareAngle+float(glareTick)*float(M_PI)/35.f:glareAngle-float(glareTick)*float(M_PI)/35.f;
                    me().orientation=a;darkGlare();++glareTick;
                    if(glareTick>35){scheduler.cancelAll();setReactState(2);removeAurasDueToSpell(kRedColoration);removeAurasDueToSpell(kFreezeAnim);interruptNonMeleeSpells();scheduleTask(false);}
                    else t.repeat(1000);
                });
            });
        });
    }
    /// 26029 carried.
    void darkGlare() {
        const float c=std::cos(me().orientation),s=std::sin(me().orientation);
        for(auto* p:zaAqPlayers(me(),players(),100.f)) {
            const float dx=p->x-me().x,dy=p->y-me().y,ahead=dx*c+dy*s,side=-dx*s+dy*c;
            if(ahead>0.f&&std::fabs(side)<=2.5f)g.npcAuraDamage(me(),*p,kDarkGlare,32,43750+urand(0,12500),players(),false);
        }
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(ended){damage=0;return;}
        if(damage<me().health||!me().health)return;
        ended=true;interruptNonMeleeSpells();removeAurasDueToSpell(kRedColoration);
        setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,true);
        me().health=1;damage=0;setVisible(false);
        removeAllAuras();scheduler.cancelAll();
        ev.add(3000,[this]{if(auto* c=instanceCreature(kDataCthun))doActionOf(*c,kActionPhaseTwo);});
    }
    void updateAI(uint32_t diff) override {ev.update(diff);if(ended)return;LocalBossAI::updateAI(diff);}
    void justDied(uint64_t) override {if(auto* c=instanceCreature(kDataCthun))doActionOf(*c,kActionPhaseTwo);}
};

/// 4.1545 the characters C'Thun's stomach holds (Digestive Acid's carried state, read by at_cthun_stomach_exit).
std::map<uint64_t,std::pair<uint32_t,uint32_t>> cthunStomach; // character -> acid stacks, ms to the next tick

// port 15727 boss_cthun Kalimdor/TempleOfAhnQiraj/boss_cthun.cpp
/// 4.1545 boss_cthun: not selectable until his phase two (the Eye's end): Transform, 0.5 s later again with the carapace,
/// selectable, in combat with the zone; the two Flesh Tentacles; every 13.8 s a character not in the stomach is taken -
/// 3.8 s later to the stomach (its Mind Flay removed), 2 s later Digestive Acid; every 30 s the Eye's next tentacle group;
/// a Giant Claw Tentacle every 60 s (8 s first) and a Giant Eye Tentacle every 60 s (38 s first) at a random character not
/// in the stomach. Both Flesh Tentacles dead: his events stop, EMOTE_WEAKENED, the purple glow, the carapace off; 45 s
/// later all again with two new tentacles. At his death the portal and the Eye go. Deviations: Mouth Tentacle (26332,
/// refused: its summon properties) is not cast - the character goes 3.8 s later all the same; Digestive Acid (26476,
/// refused with its aura script) is carried - in the stomach 150 nature a stack each 5 s, one stack more each tick (the
/// script's recast); the carapace (26156, server-side) is carried as his taking no damage while it holds; the whisper
/// sound is not played; the Flesh Tentacle's Rocky Ground Impact at its death is not cast.
struct PortCthun : LocalBossAI {
    enum : uint32_t { kTransform=26232, kPurpleColoration=22581, kMindFlay=26143, kDigestiveAcid=26476, kFleshTentacle=15802,
                      kGiantClawTentacle=15728, kGiantEyeTentacle=15334, kPortal=15896, kDataEye=18, kEmoteWeakened=0 };
    static constexpr float kStomach[4]={-8562.0f,2037.0f,-70.0f,5.05f};
    static constexpr float kFlesh[2][4]={{-8571.0f,1990.0f,-98.0f,1.22f},{-8525.0f,1994.0f,-98.0f,2.12f}};
    uint8_t fleshKilled=0;bool carapace=false;ZaAqEvents ev;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        fleshKilled=0;carapace=false;ev.killAll();removeAurasDueToSpell(kTransform);
        setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,true);setCombatMovement(false);
        for(auto it=g.cthunStomach.begin();it!=g.cthunStomach.end();){auto* p=playerUnit(it->first);if(!p||p->instanceId==me().instanceId)it=g.cthunStomach.erase(it);else ++it;}
        LocalBossAI::reset();
    }
    void justEngagedWith(uint64_t) override {doZoneInCombat();}
    void doAction(int32_t action) override {
        if(action!=1)return;
        doCastSelf(kTransform);
        ev.add(500,[this]{doCastSelf(kTransform);carapace=true;setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,false);doZoneInCombat();});
        for(const auto& p:kFlesh)summon(kFleshTentacle,p[0],p[1],p[2],p[3],kLocalSummonCorpseTimed,5000);
        scheduleTasks();
    }
    /// NotInStomachSelector over the threat list.
    uint64_t notInStomach() {
        std::vector<uint64_t> list;
        for(const auto& e:me().threat)if(auto* p=playerUnit(e.guid);p&&!p->dead&&!g.cthunStomach.count(e.guid)&&p->z>0.f)list.push_back(e.guid);
        return list.empty()?0:list[urand(0,uint32_t(list.size()-1))];
    }
    void scheduleTasks() {
        scheduler.schedule(13800,[this](LocalTaskContext& c){
            if(const uint64_t t=notInStomach())ev.add(3800,[this,t]{
                auto* p=playerUnit(t);if(!p||p->dead)return;
                g.zaAqTeleportPlayer(*p,kStomach[0],kStomach[1],kStomach[2],kStomach[3]);
                removeAuraFromPlayer(t,kMindFlay);
                ev.add(2000,[this,t]{if(auto* q=playerUnit(t);q&&!q->dead)g.cthunStomach[t]={1,5000};});
            });
            c.repeat();
        }).schedule(30000,[this](LocalTaskContext& c){if(auto* e=instanceCreature(kDataEye))doActionOf(*e,1);c.repeat();})
          .schedule(8000,[this](LocalTaskContext& c){spawnAt(kGiantClawTentacle);c.repeat(60000);})
          .schedule(38000,[this](LocalTaskContext& c){spawnAt(kGiantEyeTentacle);c.repeat(60000);});
    }
    void spawnAt(uint32_t e){const uint64_t t=notInStomach();float x,y,z;if(t&&unitPosition(t,x,y,z))if(auto* m=summon(e,x,y,z,0.f,kLocalSummonCorpseTimed,5000))attackStart(*m,t);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {if(carapace)damage=0;LocalBossAI::damageTaken(attacker,damage);}
    void updateAI(uint32_t diff) override {
        ev.update(diff);
        for(auto it=g.cthunStomach.begin();it!=g.cthunStomach.end();) { // 26476 carried
            auto* p=playerUnit(it->first);
            if(!p||p->dead){it=g.cthunStomach.erase(it);continue;}
            if(p->instanceId!=me().instanceId||p->mapId!=me().mapId){++it;continue;}
            auto& [stacks,left]=it->second;
            if(left>diff)left-=diff;else{left=5000;g.npcAuraDamage(me(),*p,kDigestiveAcid,8,150u*stacks,players(),false);stacks=std::min<uint32_t>(stacks+1,255);}
            ++it;
        }
        if(!updateVictim())return;
        scheduler.update(diff);
    }
    void justDied(uint64_t killer) override {
        LocalBossAI::justDied(killer);
        if(auto* p=findNearestCreature(kPortal,10.f))despawnOrUnsummon(*p);
        if(auto* e=instanceCreature(kDataEye))despawnOrUnsummon(*e);
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        if(s.entry!=kFleshTentacle)return;
        if(++fleshKilled>1) {
            scheduler.cancelAll();fleshKilled=0;
            talk(kEmoteWeakened);doCastSelf(kPurpleColoration,true);carapace=false;
            scheduler.schedule(45000,[this](LocalTaskContext&){
                scheduleTasks();removeAurasDueToSpell(kPurpleColoration);carapace=true;
                for(const auto& p:kFlesh)summon(kFleshTentacle,p[0],p[1],p[2],p[3],kLocalSummonCorpseTimed,5000);
            });
        }
    }
};

/// 4.1545 the tentacles' shared part: each one's portal (its summoner told), the portal killed with it, rooted.
struct PortCthunTentacle : LocalCreatureAI {
    enum : uint32_t { kGroundRupture=26139, kMassiveGroundRupture=26478, kHamstring=26141, kMindFlay=26143, kGreenBeam=26134,
                      kThrash=3391, kSubmergeVisual=26234, kBirth=26262, kSmallPortal=15904, kGiantPortal=15910 };
    uint64_t portal=0;
    using LocalCreatureAI::LocalCreatureAI;
    virtual uint32_t portalEntry() const {return kSmallPortal;}
    void initializeAI() override {
        setCombatMovement(false);
        if(auto* p=summon(portalEntry(),me().x,me().y,me().z,me().orientation,kLocalSummonCorpse,0)) {
            p->npcReactState=0;portal=p->guid;
            if(auto* s=g.npc(me().npcSummoner))if(auto* ai=g.ensureCreatureAI(*s,players());ai&&ai->entry==s->entry)ai->justSummoned(*p);
        }
    }
    void justDied(uint64_t) override {if(auto* p=g.npc(portal);p&&!p->dead)g.npcKillSelf(*p,players());}
    uint64_t notInStomach() {
        std::vector<uint64_t> list;
        for(const auto& e:me().threat)if(auto* p=playerUnit(e.guid);p&&!p->dead&&!g.cthunStomach.count(e.guid)&&p->z>0.f)list.push_back(e.guid);
        return list.empty()?0:list[urand(0,uint32_t(list.size()-1))];
    }
};
// port 15726 npc_eye_tentacle Kalimdor/TempleOfAhnQiraj/boss_cthun.cpp
/// 4.1545 npc_eye_tentacle: in combat with the zone, Ground Rupture 0.5 s after its reset, gone after 5 min; Mind Flay at
/// a random character not in the stomach every 10-15 s (1-5 s first).
struct PortEyeTentacle : PortCthunTentacle {
    using PortCthunTentacle::PortCthunTentacle;
    void reset() override {
        doZoneInCombat();
        scheduler.schedule(500,[this](LocalTaskContext&){doCastAOE(kGroundRupture);}).schedule(300000,[this](LocalTaskContext&){despawnOrUnsummon(me());});
    }
    void justEngagedWith(uint64_t) override {scheduler.schedule(1000,5000,[this](LocalTaskContext& c){if(const uint64_t t=notInStomach())doCast(t,kMindFlay);c.repeat(10000,15000);});}
    void updateAI(uint32_t diff) override {if(!updateVictim())return;scheduler.update(diff);}
};
// port 15725 npc_claw_tentacle Kalimdor/TempleOfAhnQiraj/boss_cthun.cpp
/// 4.1545 npc_claw_tentacle: Ground Rupture 0.5 s after its reset, gone after 5 min; in combat with the zone, Hamstring
/// every 5 s (2 s first), its swing.
struct PortClawTentacle : PortCthunTentacle {
    using PortCthunTentacle::PortCthunTentacle;
    void reset() override {scheduler.schedule(500,[this](LocalTaskContext&){doCastAOE(kGroundRupture);}).schedule(300000,[this](LocalTaskContext&){despawnOrUnsummon(me());});}
    void justEngagedWith(uint64_t) override {doZoneInCombat();scheduler.schedule(2000,[this](LocalTaskContext& c){doCastVictim(kHamstring);c.repeat(5000);});}
    void updateAI(uint32_t diff) override {if(!updateVictim())return;scheduler.update(diff);doMeleeAttackIfReady();}
};
// port 15728 npc_giant_claw_tentacle Kalimdor/TempleOfAhnQiraj/boss_cthun.cpp
/// 4.1545 npc_giant_claw_tentacle: Massive Ground Rupture 0.5 s after its reset; in combat with the zone; every 10 s, its
/// victim out of reach, the nearest character within 5 yd (none: it submerges - its portal gone, full health, not
/// selectable, and 5 s later it emerges at a random character not in the stomach with a new portal, Birth and Massive
/// Ground Rupture); Hamstring every 10 s (2 s first), Thrash every 10 s (5 s first), its swing from 3 s on.
struct PortGiantClawTentacle : PortCthunTentacle {
    bool canAttack=false;
    using PortCthunTentacle::PortCthunTentacle;
    uint32_t portalEntry() const override {return kGiantPortal;}
    void reset() override {canAttack=false;scheduler.schedule(500,[this](LocalTaskContext&){doCastAOE(kMassiveGroundRupture);});}
    void justEngagedWith(uint64_t) override {doZoneInCombat();scheduleTasks();}
    void scheduleTasks() {
        scheduler.schedule(10000,[this](LocalTaskContext& c){
            if(const uint64_t v=victim();v&&!withinMeleeRange(v)){if(const uint64_t n=selectNearbyPlayer(5.f))attackStart(me(),n);else{submerge();return;}}
            c.repeat();})
                 .schedule(2000,[this](LocalTaskContext& c){doCastVictim(kHamstring);c.repeat(10000);})
                 .schedule(5000,[this](LocalTaskContext& c){doCastSelf(kThrash);c.repeat(10000);})
                 .schedule(3000,[this](LocalTaskContext&){canAttack=true;});
    }
    void submerge() {
        if(selectNearbyPlayer(5.f))return;
        if(auto* p=g.npc(portal);p&&!p->dead)despawnOrUnsummon(*p);
        doCastSelf(kSubmergeVisual);me().health=me().maxHealth;
        setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,true);
        scheduler.cancelAll();canAttack=false;
        scheduler.schedule(5000,[this](LocalTaskContext&){emerge();});
    }
    void emerge() {
        const uint64_t t=notInStomach();float x,y,z;if(!t||!unitPosition(t,x,y,z))return;
        nearTeleportTo(x,y,z,0.f);
        if(auto* p=summon(kGiantPortal,x,y,z,0.f,kLocalSummonCorpse,0)){p->npcReactState=0;portal=p->guid;}
        removeAurasDueToSpell(kSubmergeVisual);doCastSelf(kBirth);doCastAOE(kMassiveGroundRupture,true);
        setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,false);
        scheduleTasks();
    }
    void updateAI(uint32_t diff) override {if(!updateVictim())return;scheduler.update(diff);if(canAttack)doMeleeAttackIfReady();}
};
// port 15334 npc_giant_eye_tentacle Kalimdor/TempleOfAhnQiraj/boss_cthun.cpp
/// 4.1545 npc_giant_eye_tentacle: Massive Ground Rupture 0.5 s after its reset; Eye Beam at a random character not in the
/// stomach every 2.1 s (1-5 s first); in combat with the zone.
struct PortGiantEyeTentacle : PortCthunTentacle {
    using PortCthunTentacle::PortCthunTentacle;
    uint32_t portalEntry() const override {return kGiantPortal;}
    void reset() override {
        scheduler.schedule(500,[this](LocalTaskContext&){doCastAOE(kMassiveGroundRupture);})
                 .schedule(1000,5000,[this](LocalTaskContext& c){if(const uint64_t t=notInStomach())doCast(t,kGreenBeam);c.repeat(2100);});
    }
    void justEngagedWith(uint64_t) override {doZoneInCombat();}
    void updateAI(uint32_t diff) override {if(!updateVictim())return;scheduler.update(diff);}
};
