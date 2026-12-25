// boss ports unblocked by the spell-mechanism block (round 3): Maexxna with her Web Wrap, Morogrim Tidewalker with his
// Watery Graves, Netherspite with his beams, Gahz'ranka with his Slam. Each port follows its AzerothCore 4e80596 script;
// the deviations are noted where they sit.

// ---------------------------------------------------------------- Naxxramas: Maexxna (boss_maexxna.cpp)
/// boss_maexxna: Web Spray, Poison Shock, Necrotic Poison, Frenzy below 30 %, eight spiderlings every 40 s, and the Web
/// Wrap of one player (two in 25-man) who is not the tank: thrown at a random wall spot, pacified, then stunned in the web.
/// spell_web_wrap_damage's second tick (the webbed player's Web Wrap 28627: the Web Wrap creature 16486 at itself) is
/// done here (wrapTick); boss_maexxna_webwrap's frees the player at the cocoon's death and dies with its player (52512).
/// NOT kept: 28627's transform of the player (17286), the persistent "immortal" data (achievement), the fly flag.
// port 15952 boss_maexxna Northrend/Naxxramas/boss_maexxna.cpp
struct PortMaexxna : LocalBossAI {
    enum : uint32_t { kWebSpray=29484, kPoisonShock=28741, kNecroticPoison=54121, kFrenzy=54123, kWebWrapStun=28622,
                      kWebWrapPacify=28618, kWebWrapNpc=16486, kSpiderling=17055,
                      evWebSpray=1, evPoisonShock=2, evNecroticPoison=3, evWebWrap=4, evHealthCheck=5, evSpiderlings=6, evApplyStun=7 };
    enum : uint8_t { kEmoteSpiders=0, kEmoteWebWrap=1, kEmoteWebSpray=2 };
    static constexpr float kWrapPos[7][3]={{3496.615f,-3834.182f,320.7863f},{3509.108f,-3833.922f,320.4750f},{3523.644f,-3838.309f,320.5775f},
        {3538.152f,-3846.353f,320.5188f},{3546.219f,-3856.167f,320.9324f},{3555.135f,-3869.507f,320.8307f},{3560.282f,-3886.143f,321.2827f}};
    std::vector<uint64_t> wraps; // players thrown, waiting for the stun
    struct Cocoon { uint64_t wrap=0,victim=0; };
    std::vector<Cocoon> cocoons;
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();wraps.clear();cocoons.clear();}
    bool isInRoom() {
        if(distance2(self->x,self->y,self->z,3486.6f,-3890.6f,291.8f)>100.f*100.f){enterEvadeMode();return false;}
        return true;
    }
    void justEngagedWith(uint64_t who) override {
        _justEngagedWith();(void)who;
        setInCombatWithZone();
        events.schedule(evWebWrap,20000);
        events.schedule(evWebSpray,40000);
        events.schedule(evPoisonShock,10000);
        events.schedule(evNecroticPoison,5000);
        events.schedule(evHealthCheck,1000);
        events.schedule(evSpiderlings,30000);
    }
    void justSummoned(LocalRealmNpc& s) override {
        if(s.entry==kSpiderling) {
            doZoneInCombat(&s);
            if(const uint64_t t=selectTarget(Select::Random,0))attackStart(s,t);
        }
        summons.push_back(s.guid);
    }
    /// boss_maexxna_webwrap::JustDied: the living player loses the stun (and 28627, not carried).
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        std::erase(summons,s.guid);
        for(auto it=cocoons.begin();it!=cocoons.end();) {
            if(it->wrap!=s.guid){++it;continue;}
            if(auto* p=playerUnit(it->victim);p&&!p->dead&&p->health)
                std::erase_if(g.npcPeriodic,[&](const auto& a){const bool gone=a.target==p->guid&&a.spell==kWebWrapStun;
                    if(gone){g.npcControlEnded(a,p);g.npcAuraRemoved(a);}return gone;});
            it=cocoons.erase(it);
        }
    }
    void killedUnit(uint64_t) override {}
    /// WebTargetSelector: a player, not the tank, not webbed already.
    void doCastWebWrap() {
        const uint32_t count=raidMode(1u,2u); // RAID_MODE(1, 2): spawn mode 1 the 25-character raid (4.1707 the helper)
        std::vector<uint64_t> candidates;
        for(const auto& e:self->threat) {
            auto* p=playerUnit(e.guid);
            if(!p||p->dead||!p->health||p->mapId!=self->mapId||p->instanceId!=self->instanceId||e.guid==self->targetGuid||unitHasAura(e.guid,kWebWrapStun))continue;
            candidates.push_back(e.guid);
        }
        if(candidates.empty())return;
        std::array<uint32_t,7> positions{0,1,2,3,4,5,6};
        for(size_t i=positions.size()-1;i>0;--i)std::swap(positions[i],positions[urand(0,uint32_t(i))]); // RandomShuffle
        for(uint32_t i=0;i<count&&!candidates.empty();++i) {
            const auto* pos=kWrapPos[positions[i]];
            const size_t pick=candidates.size()>1?urand(0,uint32_t(candidates.size()-1)):0;
            const uint64_t target=candidates[pick];candidates.erase(candidates.begin()+std::ptrdiff_t(pick));
            auto* p=playerUnit(target);if(!p)continue;
            // the smooth arc that avoids the ceiling: KnockbackFrom(pos, -horizontal, vertical) - towards the spot
            const float distXY=std::hypot(pos[0]-p->x,pos[1]-p->y);
            const float horizontal=distXY/1.5f;
            const float vertical=distXY<=10.f?12.f:distXY<=20.f?16.f:distXY<=30.f?20.f:distXY<=40.f?24.f:28.f;
            Impl::arenaKnockback(*p,pos[0],pos[1],-horizontal,vertical);
            castSpell(target,kWebWrapPacify,true); // pacify silence for 5 seconds
            wraps.push_back(target);
        }
        events.schedule(evApplyStun,2000);
    }
    /// spell_web_wrap_damage: at the second tick (Amplitude 2000) the webbed player summons the Web Wrap at itself.
    void wrapTick(uint64_t victim) {
        auto* p=playerUnit(victim);
        if(!p||p->dead||!p->health||!unitHasAura(victim,kWebWrapStun)||self->dead)return;
        if(auto* w=summon(kWebWrapNpc,p->x,p->y,p->z,p->orientation,kLocalSummonTimed,55000)) // 28627: SpellDuration 265 (55 s)
            cocoons.push_back({w->guid,victim});
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
        case evWebSpray:talk(kEmoteWebSpray);castSpell(guid,kWebSpray,true);events.repeat(40000);break;
        case evPoisonShock:doCastVictim(kPoisonShock);events.repeat(10000);break;
        case evNecroticPoison:doCastVictim(kNecroticPoison);events.repeat(30000);break;
        case evSpiderlings:
            talk(kEmoteSpiders);
            for(int i=0;i<8;++i)summon(kSpiderling,self->x,self->y,self->z,self->orientation,kLocalSummonManual,0);
            events.repeat(40000);
            break;
        case evHealthCheck:
            if(healthBelowPct(30)){castSpell(guid,kFrenzy,true);break;}
            events.repeat(1000);
            break;
        case evWebWrap:talk(kEmoteWebWrap);doCastWebWrap();events.repeat(40000);break;
        case evApplyStun:
            // player->CastSpell(player, SPELL_WEB_WRAP_STUN, true): carried as Maexxna's cast at the player (the rows aim
            // at the unit target, npc_spell_scripts.py _web_wrap).
            for(const uint64_t p:wraps)
                if(playerUnit(p)&&castSpell(p,kWebWrapStun,true))
                    scheduler.schedule(4000,[this,p](LocalTaskContext&){wrapTick(p);});
            wraps.clear();
            break;
        default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        if(!isInRoom())return;
        // boss_maexxna_webwrap::UpdateAI: a cocoon whose player died casts Web Wrap (kill webs) 52512 - its own death.
        for(auto it=cocoons.begin();it!=cocoons.end();) {
            auto* p=playerUnit(it->victim);auto* w=creatureUnit(it->wrap);
            if(w&&!w->dead&&(!p||p->dead||!p->health)){g.setNotice(kLocalNoticeInstakillLog,w->guid,w->guid,52512u,*w);g.npcKillSelf(*w,players());it=cocoons.erase(it);continue;} // P20 52512's INSTAKILL log
            if(!w||w->dead){it=cocoons.erase(it);continue;}
            ++it;
        }
        if(!updateVictim())return;
        events.update(diff);
        scheduler.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()){executeEvent(id);if(casting())return;}
        doMeleeAttackIfReady();
    }
};
/// boss_maexxna_webwrap (NullCreatureAI): the cocoon neither moves nor fights; its victim's release and its own death at
/// the victim's are kept by PortMaexxna (summonedCreatureDies, updateAI).
// port 16486 boss_maexxna_webwrap Northrend/Naxxramas/boss_maexxna.cpp
struct PortMaexxnaWebWrap : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);setCombatMovement(false);}
    void updateAI(uint32_t) override {}
};

// ---------------------------------------------------------------- Serpentshrine Cavern: Morogrim Tidewalker
/// boss_morogrim_tidewalker: Tidal Wave every 20 s; every 25 s Watery Grave (above 25 %: four players around him, not his
/// victim, each sent to its own grave) or the four Water Globules (below); Earthquake every 45-60 s with the murlocs 8 s
/// later. spell_morogrim_tidewalker_watery_grave (38028's DUMMY at the enemies within 28 yd: the victim left out,
/// RandomResize(4) - CastCustomSpell's MaxAffectedTargets 4 - and each hit unit taking the next of the four grave spells
/// 38023 / 38024 / 38025 / 37850 from the caster) is done here (wateryGrave): 38028 itself carries nothing else.
/// The murloc loop casts SPELL_SUMMON_MURLOC1 + 0..10; the eleventh (39823, a SCRIPT_EFFECT whisper to a controller) summons
/// nothing and is not cast.
// port 21213 boss_morogrim_tidewalker Outland/CoilfangReservoir/SerpentShrine/boss_morogrim_tidewalker.cpp
struct PortMorogrimTidewalker : LocalBossAI {
    enum : uint32_t { kTidalWave=37730, kEarthquake=37764, kMurloc1=39813 };
    enum : uint8_t { kSayAggro=0, kSaySummon=1, kSaySummonBubble=2, kSaySlay=3, kSayDeath=4, kEmoteWateryGrave=5, kEmoteEarthquake=6,
                     kEmoteWateryGlobules=7 };
    static constexpr uint32_t kGraves[4]={38023,38024,38025,37850};
    static constexpr uint32_t kGlobules[4]={37854,37858,37860,37861};
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();}
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);g.smartSetInCombatWithZone(s,0.f,players());}
    void justDied(uint64_t) override {talk(kSayDeath);_justDied();}
    void wateryGrave() {
        std::vector<uint64_t> targets;
        for(auto* p:players())
            if(p&&!p->dead&&p->health&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&p->guid!=self->targetGuid&&
               distance2(self->x,self->y,self->z,p->x,p->y,p->z)<=28.f*28.f&&g.npcCanAttack(*p,*self))targets.push_back(p->guid);
        while(targets.size()>4)targets.erase(targets.begin()+std::ptrdiff_t(urand(0,uint32_t(targets.size()-1)))); // RandomResize
        uint32_t next=0;
        for(const uint64_t t:targets)if(next<4)castSpell(t,kGraves[next++],true);
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayAggro);
        scheduler.schedule(10000,[this](LocalTaskContext& c){doCastVictim(kTidalWave);c.repeat(20000);});
        scheduler.schedule(20000,[this](LocalTaskContext& c){
            talk(kSaySummonBubble);
            if(healthAbovePct(25)){talk(kEmoteWateryGrave);wateryGrave();}
            else{talk(kEmoteWateryGlobules);for(const uint32_t s:kGlobules)doCastSelf(s,true);}
            c.repeat(25000);
        });
        scheduler.schedule(40000,[this](LocalTaskContext& c){
            talk(kEmoteEarthquake);
            doCastSelf(kEarthquake);
            scheduler.schedule(8000,[this](LocalTaskContext&){talk(kSaySummon);for(uint32_t s=kMurloc1;s<kMurloc1+10;++s)doCastSelf(s,true);});
            c.repeat(45000,60000);
        });
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- Zul'Gurub: Gahz'ranka (boss_gahzranka.cpp)
/// boss_gahzranka: summoned by spell_pagles_point_cast (the Mudskunk Lure at Pagle's Pointe) and swimming its path
/// (entry * 10); Thrash on itself at the pull, Frost Breath, Massive Geyser and Slam (24326: spell_gahzranka_slam's threat
/// wipe is the runtime's npcThreatWipeFew). NOT kept: the summon itself - Pagle's Point Cast is a character's fishing
/// spell script the realm does not run, so the port stays dormant until that summon exists.
// port 15114 boss_gahzranka EasternKingdoms/ZulGurub/boss_gahzranka.cpp
struct PortGahzranka : LocalBossAI {
    enum : uint32_t { kFrostBreath=16099, kMassiveGeyser=22421, kSlam=24326, kThrash=3417 };
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();}
    void isSummonedBy(uint64_t) override {moveWaypoint(entry*10,false);}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        addAura(kThrash,guid);
        scheduleTimedEvent(0,8000,[this]{doCastVictim(kFrostBreath);},8000,20000);
        scheduleTimedEvent(0,25000,[this]{doCastVictim(kMassiveGeyser);},22000,32000);
        scheduleTimedEvent(0,15000,[this]{doCastVictim(kSlam,true);},12000,20000);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- Karazhan: Netherspite (boss_netherspite.cpp)
/// boss_netherspite: the portal phase (60 s: the three portals' beams, Empowerment with Netherburn, a Void Zone every 15 s)
/// and the banish phase (30 s: rooted, Netherbreath every 5-7 s), Nether Infusion and the roar at 9 minutes; the massive
/// door shuts while he fights. UpdatePortals each second picks, per portal, the living player closest to the portal who is
/// on the beam (between Netherspite and the portal, within 1.5 yd of the line) and not exhausted - else Netherspite - and
/// gives it the beam's buff (30421 / 30422 / 30423 on a player: carried as this port's aura at the player, npc_spell_scripts
/// _beam_buff; 30466 / 30467 / 30468 on Netherspite); the red beam's player takes his aggro. The beams' removal links
/// (spell_linked_spell: Nether Exhaustion 38637 / 38638 / 38639 when a player's buff ends) are kept here (exhaustion).
/// NOT kept: Serenity's -200 maximum mana (npc_spell_scripts.py), the beam visual's target switch is a new beamer creature
/// as in the reference.
// port 15689 boss_netherspite EasternKingdoms/Karazhan/boss_netherspite.cpp
struct PortNetherspite : LocalBossAI {
    enum : uint32_t { kNetherburnAura=30522, kVoidZone=37063, kNetherInfusion=38688, kNetherbreath=38523, kBanishVisual=39833,
                      kBanishRoot=42716, kEmpowerment=38549, kNetherspiteRoar=38684, kMassiveDoor=185521 };
    enum : uint8_t { kEmotePhaseBanish=0, kEmotePhasePortal=1, kGroupPortal=1, kGroupBanish=2 };
    static constexpr float kPortalCoord[3][3]={{-11195.353516f,-1613.237183f,278.237258f},{-11137.846680f,-1685.607422f,278.239258f},
                                               {-11094.493164f,-1591.969238f,279.949188f}};
    static constexpr uint32_t kPortalId[3]={17369,17367,17368}, kPortalVisual[3]={30487,30490,30491}, kPortalBeam[3]={30465,30464,30463},
        kPlayerBuff[3]={30421,30422,30423}, kNetherBuff[3]={30466,30467,30468}, kPlayerDebuff[3]={38637,38638,38639};
    bool berserk=false;
    uint64_t portalGuid[3]{}, beamerGuid[3]{}, beamTarget[3]{};
    std::array<std::vector<uint64_t>,3> buffed; // the players holding each beam's buff at the last update
    using LocalBossAI::LocalBossAI;
    static float dist(float xa,float ya,float xb,float yb){return std::sqrt((xa-xb)*(xa-xb)+(ya-yb)*(ya-yb));}
    /// IsBetween: the target nearer to both ends than they are apart, within 1.5 yd of the line.
    bool isBetween(float xn,float yn,float xh,float yh,float xp,float yp) const {
        const float span=dist(xn,yn,xp,yp);
        if(span<=0.f||dist(xn,yn,xh,yh)>=span||dist(xp,yp,xh,yh)>=span)return false;
        return std::abs((xn-xp)*yh+(yp-yn)*xh-xn*yp+xp*yn)/span<1.5f;
    }
    void handleDoors(bool open){if(const auto* door=findNearestGameObject(kMassiveDoor,200.f))setGoState(door,open?0u:1u);}
    void reset() override {_reset();berserk=false;handleDoors(true);destroyPortals();}
    void despawn(uint64_t& id){if(auto* m=creatureUnit(id))despawnOrUnsummon(*m);id=0;}
    void destroyPortals() {
        for(int i=0;i<3;++i){despawn(portalGuid[i]);despawn(beamerGuid[i]);beamTarget[i]=0;}
    }
    void summonPortals() {
        const uint32_t r=urand(0,3);
        uint8_t pos[3];
        pos[0]=uint8_t((r%2)?(r>1?2:1):0);
        pos[1]=uint8_t((r%2)?0:(r>1?2:1));
        pos[2]=uint8_t(r>1?1:2); // the blue portal never on the left side
        for(int i=0;i<3;++i)
            if(auto* portal=summon(kPortalId[i],kPortalCoord[pos[i]][0],kPortalCoord[pos[i]][1],kPortalCoord[pos[i]][2],0.f,kLocalSummonTimed,60000)) {
                portalGuid[i]=portal->guid;
                addAuraOn(*portal,kPortalVisual[i]);
            }
    }
    void addAuraOn(LocalRealmNpc& m,uint32_t spell){auto* saved=self;self=&m;addAura(spell,m.guid);self=saved;}
    /// the beams' removal links: a player whose beam buff ended takes that beam's exhaustion.
    void exhaustion(int j,const std::vector<uint64_t>& now) {
        for(const uint64_t id:buffed[j])
            if(std::find(now.begin(),now.end(),id)==now.end())if(auto* p=playerUnit(id);p&&!p->dead&&p->health&&!unitHasAura(id,kPlayerBuff[j]))
                addAura(kPlayerDebuff[j],id);
    }
    void updatePortals() {
        for(int j=0;j<3;++j) {
            auto* portal=creatureUnit(portalGuid[j]);
            if(!portal||portal->dead)continue;
            uint64_t target=guid;float best=dist(self->x,self->y,portal->x,portal->y);
            for(auto* p:players()) {
                if(!p||p->dead||!p->health||p->mapId!=self->mapId||p->instanceId!=self->instanceId)continue;
                const float d=dist(p->x,p->y,portal->x,portal->y);
                if(d<best&&!unitHasAura(p->guid,kPlayerDebuff[j])&&isBetween(self->x,self->y,p->x,p->y,portal->x,portal->y)){best=d;target=p->guid;}
            }
            if(target!=guid)addAura(kPlayerBuff[j],target);else addAura(kNetherBuff[j],guid);
            std::vector<uint64_t> holders;
            for(auto* p:players())if(p&&unitHasAura(p->guid,kPlayerBuff[j]))holders.push_back(p->guid);
            exhaustion(j,holders);buffed[j]=std::move(holders);
            if(beamTarget[j]!=target) {
                beamTarget[j]=target;
                if(auto* old=creatureUnit(beamerGuid[j])){castSpellBy(*old,target,kPortalBeam[j]);despawnOrUnsummon(*old);beamerGuid[j]=0;}
                if(auto* beamer=summon(kPortalId[j],portal->x,portal->y,portal->z,portal->orientation,kLocalSummonTimed,60000)) {
                    castSpellBy(*beamer,target,kPortalBeam[j]);beamerGuid[j]=beamer->guid;
                }
            }
            // the red beam's player takes his aggro
            if(j==0&&target!=guid&&self->targetGuid!=target)addThreat(target,100000+threatOf(self->targetGuid));
        }
    }
    void switchToPortalPhase(bool aggro=false) {
        if(!aggro)talk(kEmotePhasePortal);
        scheduler.cancelGroup(kGroupBanish);
        removeAurasDueToSpell(kBanishRoot);removeAurasDueToSpell(kBanishVisual);
        summonPortals();
        scheduler.schedule(60000,[this](LocalTaskContext&){if(!casting())switchToBanishPhase();})
            .scheduleGroup(10000,kGroupPortal,[this](LocalTaskContext& c){updatePortals();c.repeat(1000);})
            .scheduleGroup(10000,kGroupPortal,[this](LocalTaskContext& c){doCastSelf(kEmpowerment);addAura(kNetherburnAura,guid);c.repeat(90000);})
            .scheduleGroup(15000,kGroupPortal,[this](LocalTaskContext& c){doCastRandomTarget(kVoidZone,0,45.f,true,true,false);c.repeat(15000);});
    }
    void switchToBanishPhase() {
        talk(kEmotePhaseBanish);
        scheduler.cancelGroup(kGroupPortal);
        removeAurasDueToSpell(kEmpowerment);removeAurasDueToSpell(kNetherburnAura);
        doCastSelf(kBanishVisual,true);doCastSelf(kBanishRoot,true);
        destroyPortals();
        scheduler.schedule(30000,[this](LocalTaskContext&){switchToPortalPhase();resetAllThreat();})
            .scheduleGroup(10000,kGroupBanish,[this](LocalTaskContext& c){doCastRandomTarget(kNetherbreath,0,40.f,true);c.repeat(5000,7000);});
        for(const uint32_t b:kNetherBuff)removeAurasDueToSpell(b);
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        handleDoors(false);
        switchToPortalPhase(true);
        doZoneInCombat();
        scheduler.schedule(9*60000,[this](LocalTaskContext&){if(!berserk){doCastSelf(kNetherInfusion);doCastAOE(kNetherspiteRoar);berserk=true;}});
    }
    /// the portals and beamers neither fight nor move (BossAI::JustSummoned's DoZoneInCombat is not called by the reference
    /// for them: SummonCreature from the portal itself, TEMPSUMMON_TIMED_DESPAWN).
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);s.npcReactState=0;s.npcCombatMove=false;}
    void justDied(uint64_t) override {_justDied();handleDoors(true);destroyPortals();}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};
