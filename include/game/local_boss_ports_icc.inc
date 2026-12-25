// boss ports: Icecrown Citadel part 1 (map 631), the Lower Spire's first wing - boss_lord_marrowgar with npc_coldflame
// and npc_bone_spike (boss_lord_marrowgar.cpp), boss_lady_deathwhisper with npc_cult_fanatic, npc_cult_adherent and
// npc_vengeful_shade and at_lady_deathwhisper_entrance (boss_lady_deathwhisper.cpp), boss_deathbringer_saurfang with
// npc_high_overlord_saurfang_icc, npc_saurfang_event and npc_icc_blood_beast (boss_deathbringer_saurfang.cpp).
//
// The encounter states, the door rules (Marrowgar's entrance and ice walls, the Oratory of the Damned's entrance) and the
// stored creatures are the generated instance tables (instance_icecrown_citadel's DoorData and SetBossNumber). What
// instance_icecrown_citadel adds for these three bosses and is kept here: CheckRequiredBosses for Lady Deathwhisper
// (Lord Marrowgar done, else she evades) and, 4.1636, the weekly quest roll at Marrowgar's death (icecrownCitadelWeekly,
// local_instance_ports.inc; Darnavan, see PortLadyDeathwhisper). Not kept: the transporters' selectable flags, the gunship spawn at her death, the
// Deathbringer's Cache flags (the encounter chest comes from the generated encounter loot), the achievements (Boned, Full
// House, I've Gone and Made a Mess), the Alliance swap of High Overlord Saurfang to Muradin Bronzebeard (the local realm
// always runs the Horde intro: only 37187 and its Kor'kron Reavers are spawned) and the Icecrown Gunship Battle itself
// (boss_icecrown_gunship_battle.cpp: two moving transports, their cannons and boarding parties - the local realm has no
// gunship transports), see PortDeathbringerSaurfang for the requirement it would set.
//
// The Is25ManRaid() and IsHeroic() branches are kept where each port names them (4.1707 - 4.1899: the 25-man summons and
// counts, the heroic phase-two waves, Scent of Blood, the 25-player Darnavan). 4.1900 Dominate Mind (71289) is carried in the
// modes that have it (GetDifficulty() != 10-man normal: from 30 s, 40-45 s; RAID_MODE(0, 1, 1, 3) characters within 150 yd
// that are neither her victim nor a summon's): her line and the character held 12 s (its 200 % damage and the charm that
// turns it on its raid are not carried - the local realm cannot hand a character to a creature).
//
// Spells the generator refuses are carried by the ports, each named where it is: the damage of a refused spell is dealt as
// that spell's damage (Impl::npcAuraDamage, the spell's school and its Spell.dbc base points and die sides), at the targets
// its implicit targets would pick, with no aura, knockback or visual of its own.

struct icc { // a struct: these helpers are members of LocalGameplay::Impl
static constexpr uint32_t kMap=631;
static constexpr uint32_t kMarrowgar=36612,kColdflame=36672,kBoneSpike=36619,kDeathwhisper=36855,kCultFanatic=37890,
                          kCultAdherent=37949,kReanimatedFanatic=38009,kReanimatedAdherent=38010,kDeformedFanatic=38135,
                          kEmpoweredAdherent=38136,kVengefulShade=38222,kWorldTrigger=22515,kSaurfang=37813,kBloodBeast=38508,
                          kHighOverlord=37187,kKorkronReaver=37920;
static constexpr uint32_t kBossMarrowgar=0,kBossDeathwhisper=1,kBossSaurfang=3;
static constexpr uint32_t kBerserk=26662;
/// Every living character in the creature's instance.
static std::vector<LocalRealmPlayer*> instancePlayers(LocalCreatureAI& ai) {
    std::vector<LocalRealmPlayer*> out;
    const auto& m=ai.me();
    for(auto* p:ai.players())if(p&&!p->dead&&p->health&&!p->ghost&&p->mapId==m.mapId&&p->instanceId==m.instanceId)out.push_back(p);
    return out;
}
/// A refused spell's damage, shown as that spell.
static void carriedDamage(LocalCreatureAI& ai,LocalRealmPlayer& p,uint32_t spell,uint32_t school,uint32_t amount) {
    ai.g.npcAuraDamage(ai.me(),p,spell,school,amount,ai.players(),false);
}
static void carriedDamage(LocalCreatureAI& ai,LocalRealmPlayer& p,uint32_t spell,uint32_t school,uint32_t lo,uint32_t hi) {
    carriedDamage(ai,p,spell,school,ai.urand(lo,hi));
}
static bool alive(const LocalRealmNpc* m){return m&&!m->dead&&!m->npcUnsummoned&&!m->npcDespawned;}
static float dist2d(float ax,float ay,float bx,float by){return std::sqrt((ax-bx)*(ax-bx)+(ay-by)*(ay-by));}
};

/// 4.1579 a port's own swing detection: the realm's creature melee resets the swing timer (LocalRealmNpc::attackTimer) when
/// it swings; a port that must react to its own melee hits (an AuraScript proc on the creature's melee: Blood Link, Mark of
/// the Fallen Champion's 72256, Vengeful Blast Passive) sees the reset at its next update. Deviation (commented on each user):
/// a swing that missed, was dodged or parried counts too (the procs need damage or an absorb).
struct LocalSwingWatch {
    float last=0.f;
    bool started=false;
    bool swung(const LocalRealmNpc& m) {
        if(!started){started=true;last=m.attackTimer;return false;}
        const bool reset=m.attackTimer>last+0.05f;
        last=m.attackTimer;
        return reset;
    }
};

// ================================================================ Lord Marrowgar

// port 36612 boss_lord_marrowgar Northrend/IcecrownCitadel/boss_lord_marrowgar.cpp
/// 4.1579 boss_lord_marrowgar (BossAI). His line when a character comes within 100 yd the first time (SAY_ENTER_ZONE); the
/// aggro line, zone combat. Bone Slice from 10 s (and 10 s after each Bone Storm), Bone Spike Graveyard at 10-15 s (15-20 s;
/// in normal mode not during Bone Storm), Coldflame every 5 s (not during Bone Storm), Bone Storm at 45-50 s (90-95 s): the
/// emote and the line, 3 s of casting in place, then 20 s of storm - every 5 s he charges the farthest character on his
/// threat list west of the main gate (else the top of it; east of the gate: he evades) and at each arrival spreads four
/// Coldflames diagonally; afterwards he takes his victim again. Berserk with the line at 10 min. He attacks nobody east of
/// the main gate (CanAIAttack: x < -337). A slay line on characters, the death line.
/// Deviations:
///  * Bone Slice 69055 (spell_marrowgar_bone_slice) is refused: while it is on, his white swings are replaced by the port's
///    swing every attack period - 200 % weapon damage (SPELL_EFFECT_WEAPON_PERCENT_DAMAGE 200) split evenly among up to two
///    characters within 5 yd of his victim (the victim first), shown as Bone Slice; no crit, block or avoidance roll.
///  * Bone Spike Graveyard 69057 (spell_marrowgar_bone_spike_graveyard) and Bone Spike 69062 are refused: after the 3 s cast
///    time the port picks one random character within 150 yd (not his victim, not impaled, not a last Bone Slice target),
///    deals Bone Spike's 9000 physical and summons the Bone Spike on it (see PortBoneSpike), with SAY_BONESPIKE.
///  * Coldflame 69140 (spell_marrowgar_coldflame) and Coldflame 72705 (spell_marrowgar_coldflame_bonestorm) are refused:
///    the port summons the Coldflame (69138's summon, 36672) itself at the reference's point - half his size toward a random
///    character not within 1 yd (else any), 2.5 yd up - facing that character; during Bone Storm four of them 2.5 yd away
///    on the diagonals. The line-of-sight checks of the scripts are not made.
///  * Bone Storm 69076 (its periodic trigger and the 69075 damage script spell_marrowgar_bone_storm) is refused: the cast is
///    3 s of standing still, then every 2 s for 20 s every character within 100 yd takes 69075's 6000 physical divided by
///    max(sqrt(distance - 9), 1). His charge (MoveCharge at speed 25) is a point move at his run speed.
struct PortLordMarrowgar : LocalBossAI {
    enum : uint8_t { kSayEnterZone=0, kSayAggro=1, kSayBoneStorm=2, kSayBoneSpike=3, kSayKill=4, kSayDeath=5, kSayBerserk=6, kEmoteBoneStorm=7 };
    enum : uint32_t { kBoneSliceCarried=69055, kBoneSpikeCarried=69062, kBoneStormCarried=69075 };
    enum : uint32_t { evEnableBoneSlice=1, evBoneSpikeGraveyard=2, evColdflame=3, evColdflameBoneStorm=4, evWarnBoneStorm=5,
                      evBeginBoneStorm=6, evBoneStormMove=7, evEndBoneStorm=8, evEnrage=9, evSpikeCastDone=10 };
    static constexpr uint32_t kPointBoneStorm=1337;
    bool introDone=false,boneSlice=false,storm=false,stormMoving=false,spikeCasting=false;
    uint64_t lastSliceTargets[3]{};
    float sliceTimer=0.f;
    uint32_t stormTickMs=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        if(engaged()||me().dead)return;
        setReactState(2);setCombatMovement(true);
        events.schedule(evEnableBoneSlice,10000);events.schedule(evBoneSpikeGraveyard,urand(10000,15000));
        events.schedule(evColdflame,5000);events.schedule(evWarnBoneStorm,urand(45000,50000));events.schedule(evEnrage,600000);
        boneSlice=false;storm=false;stormMoving=false;spikeCasting=false;sliceTimer=0.f;stormTickMs=0;
        for(auto& t:lastSliceTargets)t=0;
        setInstanceCriteria(12775,12962,true);setInstanceCriteria(13393,13394,true); // 4.1895 DATA_BONED_ACHIEVEMENT true (Boned)
    }
    void justEngagedWith(uint64_t) override {talk(kSayAggro);_justEngagedWith();}
    void justDied(uint64_t) override {talk(kSayDeath);_justDied();}
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSayKill);}
    void moveInLineOfSight(uint64_t who) override {
        auto* p=playerUnit(who);
        if(!introDone&&!me().dead&&p&&distance2(p->x,p->y,0.f,me().x,me().y,0.f)<=10000.f){talk(kSayEnterZone);introDone=true;}
    }
    /// CanAIAttack: nobody east of the main gate.
    static bool westOfGate(float x){return x<-337.f;}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=kPointBoneStorm)return;
        stormMoving=false;
        events.schedule(evColdflameBoneStorm,0);
    }
    /// npc_coldflame summoned at a point facing `angle` (the effect value of 69140 / 72705 is the summon spell).
    void summonColdflame(float x,float y,float z,float angle) {
        if(auto* c=summon(icc::kColdflame,x,y,z,angle,kLocalSummonTimed,16000))c->orientation=angle;
    }
    /// spell_marrowgar_coldflame's target: a random character not within 1 yd of him and not impaled (else any).
    void coldflameNormal() {
        std::vector<uint64_t> cand;
        for(const auto& e:me().threat) {
            auto* p=playerUnit(e.guid);
            if(!p||p->dead||!p->health||g.boneSpikeHeld(p->guid))continue;
            if(localWithinCombatRange(distance2(me().x,me().y,me().z,p->x,p->y,p->z),1.f,ownReach(),unitReach(p->guid)))continue;
            cand.push_back(p->guid);
        }
        uint64_t t=cand.empty()?selectTarget(Select::Random,0,0.f,true):cand[urand(0,uint32_t(cand.size()-1))];
        if(!t)return;
        const float angle=angleTo(t);
        const float dist=localCreatureBoundingRadius(g.content->npc(me().entry))/2.f;
        setFacing(angle);
        summonColdflame(me().x+dist*std::cos(angle),me().y+dist*std::sin(angle),me().z+2.5f,angle);
    }
    void coldflameBoneStorm() {
        for(uint8_t i=0;i<4;++i) {
            const float a=float(M_PI)/4.f+float(i)*float(M_PI)/2.f;
            summonColdflame(me().x+2.5f*std::cos(a),me().y+2.5f*std::sin(a),me().z+2.5f,a);
        }
    }
    bool isSliceTarget(uint64_t id) const {return id&&(id==lastSliceTargets[0]||id==lastSliceTargets[1]||id==lastSliceTargets[2]);}
    /// spell_marrowgar_bone_spike_graveyard's HandleSpikes (10-man: one spike).
    void boneSpikes() {
        std::vector<LocalRealmPlayer*> valid;
        for(auto* p:icc::instancePlayers(*this)) {
            if(distance2(p->x,p->y,0.f,me().x,me().y,0.f)>=150.f*150.f)continue;
            if(g.boneSpikeHeld(p->guid))continue;
            if(p->guid==victim()||isSliceTarget(p->guid))continue;
            valid.push_back(p);
        }
        if(valid.empty())return;
        auto* t=valid[urand(0,uint32_t(valid.size()-1))];
        icc::carriedDamage(*this,*t,kBoneSpikeCarried,1,9000);
        const uint64_t held=t->guid;const float x=t->x,y=t->y,z=t->z;
        if(auto* s=summon(icc::kBoneSpike,x,y,z,0.f,kLocalSummonTimed,300000))g.boneSpikeTrap(*s,held);
        talk(kSayBoneSpike);
    }
    /// Bone Slice's carried swing: 200 % weapon damage split among up to two characters within 5 yd of the victim.
    void boneSliceSwing() {
        auto* v=playerUnit(victim());if(!v)return;
        std::vector<LocalRealmPlayer*> hit{v};
        for(auto* p:icc::instancePlayers(*this))if(hit.size()<2&&p!=v&&distance2(p->x,p->y,p->z,v->x,v->y,v->z)<=25.f)hit.push_back(p);
        const auto* def=g.content->npc(me().entry);if(!def)return;
        const uint32_t raw=uint32_t(std::min<uint64_t>(uint64_t(g.npcMeleeDamage(me(),g.npcWeaponRoll(me(),*def)))*2u/hit.size(),1000000u));
        for(auto& t:lastSliceTargets)t=0;
        for(size_t i=0;i<hit.size();++i){lastSliceTargets[i]=hit[i]->guid;icc::carriedDamage(*this,*hit[i],kBoneSliceCarried,1,raw);}
    }
    /// The Bone Storm target: SelectTargetList(MaxDistance, BoneStormMoveTargetSelector) - of the characters within 175 yd west
    /// of the main gate that are not his victim, the farthest (in 25-man one of the two farthest, 4.1877); else the top of the threat list within 175 yd.
    void boneStormMove() {
        // SelectTargetList(targets, Is25ManRaid() ? 2 : 1, MaxDistance, ...): the farthest one (two in 25-man), then a
        // random one of them.
        std::vector<std::pair<float,uint64_t>> picks;
        for(const auto& e:me().threat) {
            auto* p=playerUnit(e.guid);
            if(!p||p->dead||!p->health||p->guid==victim()||!westOfGate(p->x))continue;
            const float d=distance2(p->x,p->y,p->z,me().x,me().y,me().z);
            if(d>175.f*175.f)continue;
            picks.push_back({d,p->guid});
        }
        std::sort(picks.begin(),picks.end(),[](const auto& a,const auto& b){return a.first>b.first;});
        if(picks.size()>(is25ManRaid()?2u:1u))picks.resize(is25ManRaid()?2u:1u);
        uint64_t best=picks.empty()?0:picks[picks.size()==1?0:urand(0,uint32_t(picks.size()-1))].second;
        if(!best) {
            best=selectTarget(Select::MaxThreat,0,175.f,true);
            if(auto* p=playerUnit(best);p&&!westOfGate(p->x)){enterEvadeModeOf(me());return;}
        }
        float x,y,z;
        if(best&&unitPosition(best,x,y,z)){stormMoving=true;movePoint(kPointBoneStorm,x,y,z);}
    }
    void stormTick(uint32_t diff) {
        if(!storm)return;
        if(stormTickMs>diff){stormTickMs-=diff;return;}
        stormTickMs+=2000-diff;
        for(auto* p:icc::instancePlayers(*this)) {
            float d=std::sqrt(distance2(p->x,p->y,0.f,me().x,me().y,0.f));
            if(d>100.f)continue;
            d=d>=9.f?d-9.f:0.f;
            icc::carriedDamage(*this,*p,kBoneStormCarried,1,uint32_t(6000.f/std::max(std::sqrt(d),1.f)));
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(auto* v=playerUnit(victim());v&&!westOfGate(v->x)) {
            bool anyWest=false;
            for(const auto& e:me().threat)if(auto* p=playerUnit(e.guid);p&&!p->dead&&westOfGate(p->x))anyWest=true;
            if(!anyWest){enterEvadeModeOf(me());return;}
            reduceThreat(v->guid,threatOf(v->guid));
        }
        events.update(diff);
        stormTick(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evEnableBoneSlice:boneSlice=true;break;
                case evBoneSpikeGraveyard:
                    if(!storm&&!spikeCasting){spikeCasting=true;holdChase(true);events.schedule(evSpikeCastDone,3000);} // the 3 s cast time
                    else if(storm&&isHeroic())boneSpikes(); // 4.1707 IsHeroic(): also during Bone Storm, triggered (no cast time)
                    events.repeat(urand(15000,20000));
                    break;
                case evSpikeCastDone:spikeCasting=false;holdChase(false);boneSpikes();break;
                case evColdflame:if(!storm)coldflameNormal();events.repeat(5000);break;
                case evColdflameBoneStorm:coldflameBoneStorm();break;
                case evWarnBoneStorm:
                    boneSlice=false;
                    talk(kEmoteBoneStorm);talk(kSayBoneStorm);
                    setReactState(0);stopMoving();holdChase(true);
                    events.repeat(urand(90000,95000));
                    events.schedule(evBeginBoneStorm,3050);
                    break;
                case evBeginBoneStorm:
                    storm=true;stormTickMs=2000;holdChase(false);
                    events.schedule(evBoneStormMove,0);
                    events.schedule(evEndBoneStorm,raidMode<uint32_t>(20000,30000,20000,30000)+1); // 4.1707 RAID_MODE<uint32>(20000, 30000, 20000, 30000)
                    break;
                case evBoneStormMove:
                    if(stormMoving){events.repeat(1);break;}
                    events.repeat(5000);
                    boneStormMove();
                    break;
                case evEndBoneStorm:
                    storm=false;stormMoving=false;
                    stopMoving();setReactState(2);setCombatMovement(true);
                    events.cancel(evBoneStormMove);
                    events.schedule(evEnableBoneSlice,10000);
                    if(!isHeroic())events.reschedule(evBoneSpikeGraveyard,urand(15000,20000)); // 4.1707 !IsHeroic()
                    break;
                case evEnrage:doCastSelf(icc::kBerserk,true);talk(kSayBerserk);break;
                default:break;
            }
            if(casting())return;
        }
        if(storm||spikeCasting)return; // HasAura(SPELL_BONE_STORM) / the graveyard's cast
        if(boneSlice) {
            sliceTimer-=float(diff)/1000.f;
            if(sliceTimer<=0.f&&withinMeleeRange(victim())){boneSliceSwing();sliceTimer=g.npcAttackSeconds(me());}
            return;
        }
        doMeleeAttackIfReady();
    }
};

// port 36672 npc_coldflame Northrend/IcecrownCitadel/boss_lord_marrowgar.cpp
/// 4.1579 npc_coldflame (NullCreatureAI). At its summon its height is 42.5; every 450 ms it leaves Coldflame behind and steps
/// 5 yd forward (where it can see the point), for 12 s.
/// Deviation: Coldflame 69147 / 69146 (the persistent area aura 69146 is a C++ special case for the generator) is carried -
/// each flame it leaves stays 3 s, and every second a character within 3 yd of a standing flame takes 6000 frost (69146's
/// periodic damage; one hit a second however many flames overlap, as one aura per caster would).
struct PortColdflame : LocalCreatureAI {
    enum : uint32_t { kColdflameCarried=69146 };
    struct Flame { float x,y,z; uint32_t leftMs; };
    std::vector<Flame> flames;
    uint32_t stepMs=450,lifeMs=12000,tickMs=1000;
    bool started=false,stepping=true;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);setCombatMovement(false);}
    void updateAI(uint32_t diff) override {
        auto& m=me();
        if(!started){started=true;m.z=42.5f;}
        for(auto& f:flames)f.leftMs=f.leftMs>diff?f.leftMs-diff:0;
        std::erase_if(flames,[](const Flame& f){return !f.leftMs;});
        if(stepping) {
            lifeMs=lifeMs>diff?lifeMs-diff:0;
            if(!lifeMs)stepping=false;
            else if(stepMs>diff)stepMs-=diff;
            else {
                stepMs=450;
                flames.push_back({m.x,m.y,42.5f,3000});
                const float nx=m.x+5.f*std::cos(m.orientation),ny=m.y+5.f*std::sin(m.orientation);
                if(g.collision.isInLineOfSight(m.mapId,m.x,m.y,42.5f+2.f,nx,ny,42.5f+2.f,false))nearTeleportTo(nx,ny,42.5f,m.orientation);
                else stepping=false;
            }
        }
        if(tickMs>diff){tickMs-=diff;return;}
        tickMs=1000;
        for(auto* p:icc::instancePlayers(*this))
            if(std::any_of(flames.begin(),flames.end(),[&](const Flame& f){return distance2(f.x,f.y,0.f,p->x,p->y,0.f)<=9.f&&std::fabs(f.z-p->z)<5.f;}))
                icc::carriedDamage(*this,*p,kColdflameCarried,16,6000);
    }
};

/// 4.1579 the characters a Bone Spike holds, per spike (npc_bone_spike's trapped summoner).
std::unordered_map<uint64_t,uint64_t> iccBoneSpikes; // spike guid -> held character
bool boneSpikeHeld(uint64_t player) {
    std::erase_if(iccBoneSpikes,[&](const auto& e){const auto* s=npc(e.first);return !s||s->dead||s->npcUnsummoned||s->npcDespawned;});
    return std::any_of(iccBoneSpikes.begin(),iccBoneSpikes.end(),[&](const auto& e){return e.second==player;});
}
void boneSpikeTrap(LocalRealmNpc& spike,uint64_t player){iccBoneSpikes[spike.guid]=player;}

// port 36619 npc_bone_spike Northrend/IcecrownCitadel/boss_lord_marrowgar.cpp
/// 4.1579 npc_bone_spike (NullCreatureAI). It holds the character it was summoned on (Impaled); the character goes free when
/// the spike dies, when the character dies, or when Lord Marrowgar is no longer in progress (the spike then despawns).
/// Deviations: there is no seat (36619 is a vehicle template summoned as a plain creature) - the character is held at the
/// spike (put back whenever it is more than 1 yd away); Impaled 69065 (refused) is carried as 10 % of the character's
/// maximum health as physical damage every second. 4.1895 a spike standing 8 s (its event 1) clears DATA_BONED_ACHIEVEMENT.
struct PortBoneSpike : LocalCreatureAI {
    enum : uint32_t { kImpaledCarried=69065 };
    uint32_t tickMs=1000,bonedMs=8000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);setCombatMovement(false);}
    uint64_t held() const {const auto it=g.iccBoneSpikes.find(guid);return it==g.iccBoneSpikes.end()?0:it->second;}
    void release(){g.iccBoneSpikes.erase(guid);}
    void justDied(uint64_t) override {release();despawnOrUnsummon(me());}
    void updateAI(uint32_t diff) override {
        auto& m=me();
        if(m.dead)return;
        const uint64_t who=held();
        auto* p=playerUnit(who);
        if(!p||p->dead||bossState(icc::kBossMarrowgar)!=kLocalBossInProgress){release();despawnOrUnsummon(m);return;}
        if(distance2(m.x,m.y,m.z,p->x,p->y,p->z)>1.f)g.uld5TeleportPlayer(*p,m.x,m.y,m.z,p->orientation);
        if(bonedMs){if(bonedMs>diff)bonedMs-=diff;else{bonedMs=0;setInstanceCriteria(12775,12962,false);setInstanceCriteria(13393,13394,false);}}
        if(tickMs>diff){tickMs-=diff;return;}
        tickMs=1000;
        g.soloUnscaledHit([&]{icc::carriedDamage(*this,*p,kImpaledCarried,1,std::max(1u,p->maxHealth/10u));}); /* Solo-Balance: a share of health or an already scaled amount, never scaled again */
    }
};

// ================================================================ Lady Deathwhisper

// port 36855 boss_lady_deathwhisper Northrend/IcecrownCitadel/boss_lady_deathwhisper.cpp
/// 4.1579 boss_lady_deathwhisper (BossAI). Reset: full mana, Shadow Channeling. ACTION_START_INTRO (her entrance trigger,
/// once, out of combat): her seven intro lines over 58 s. Her pull needs Lord Marrowgar done (CheckRequiredBosses; else she
/// evades). At the pull: zone combat, Berserk at 10 min, Death and Decay at 10 s (22-30 s) on a random target, phase one -
/// Shadow Bolt every 2.1 s on a random target (2 s first), a cultist wave at 5 s (60 s; three cultists by the left or right
/// doors in turn, alternating fanatics and adherents, each with a teleport visual), a cultist empowered at 20-30 s (18-25
/// s): Dark Martyrdom, or Dark Transformation (a fanatic) / Dark Empowerment (an adherent) with its line; her aggro line,
/// Shadow Channeling removed, Mana Barrier. In phase one she neither chases nor melees. When a hit would take more than her
/// mana: her threat list is cleared, the phase-two line and emote, the rest of the hit reaches her health, her mana is 0 -
/// phase two: Frostbolt at 10-12 s (12 s) on her victim, Frostbolt Volley at 19-21 s (13-15 s), Touch of Insignificance at
/// 6-9 s (6-9 s), Summon Shade at 12-15 s (12 s) at a random character other than her victim. Her summons attack a random
/// character; a Vengeful Shade the character nearest to it other than her victim, and it is gone after 30 s. A slay line
/// on characters, the death line.
/// Deviations:
///  * Mana Barrier 70842 (spell_deathwhisper_mana_barrier_aura) is refused: every second the port heals her to full and
///    takes the healed amount from her mana, as the aura's periodic tick does; no aura is shown.
///  * Summon Shade 71363 (its trigger missile 71426) is refused: the port summons the Vengeful Shade at a random point within
///    12 yd of the character (71363's TARGET_DEST_TARGET_RANDOM radius).
///  * The cultists' spell hits (SpellHit on Dark Martyrdom / Transformation / Empowerment) are the port telling the cultist
///    (DoAction) after casting the trigger spell 70897 / 70895 / 70896 at it.
///  * 4.1636 the weekly quest (DATA_WEEKLY_QUEST_ID, icecrownCitadelWeekly): with Deprogramming (24869) rolled Darnavan
///    (38472, PortDarnavan) replaces the first cultist of her first wave (kept apart from her summons); her death with him
///    alive rescues him (DoAction 1) and gives the killer and the members of its group on the map his credit (39091).
///    4.1899 in the 25-player modes the Darnavan, his credit and the quest his death fails are RAID_MODE's 38485 / 39092 /
///    24875 (NPC_DARNAVAN, NPC_DARNAVAN_CREDIT, QUEST_DEPROGRAMMING); the weekly roll stays the 10-player id, as in AC.
///  * Full House is not kept.
struct PortLadyDeathwhisper : LocalBossAI {
    enum : uint8_t { kSayIntro1=0, kSayIntro2=1, kSayIntro3=2, kSayIntro4=3, kSayIntro5=4, kSayIntro6=5, kSayIntro7=6, kSayAggro=7,
                     kSayPhase2=8, kEmotePhase2=9, kSayDarkEmpowerment=11, kSayDarkTransformation=12, kSayKill=14,
                     kSayBerserk=15, kSayDeath=16 };
    enum : uint32_t { kShadowChanneling=43897, kDeathAndDecay=71001, kShadowBolt=71254, kDarkMartyrdomT=70897,
                      kDarkTransformationT=70895, kDarkEmpowermentT=70896, kFrostbolt=71420, kFrostboltVolley=72905,
                      kTouchOfInsignificance=71204, kTeleportVisual=52096 };
    enum : uint32_t { evIntro2=1, evIntro3=2, evIntro4=3, evIntro5=4, evIntro6=5, evIntro7=6, evBerserk=7, evDeathAndDecay=8,
                      evShadowBolt=10, evSummonWaveP1=11, evEmpowerCultist=12, evFrostbolt=13, evFrostboltVolley=14,
                      evTouch=15, evSummonShade=16, evSummonWaveP2=17, evDominateMind=18 };
    enum : uint8_t { kPhaseIntro=1, kPhaseOne=2, kPhaseTwo=3 };
    static constexpr float kSummonPos[7][4]={
        {-578.7066f,2154.167f,51.01529f,1.692969f},{-598.9028f,2155.005f,51.01530f,1.692969f},{-619.2864f,2154.460f,51.01530f,1.692969f},
        {-578.6996f,2269.856f,51.01529f,4.590216f},{-598.9688f,2269.264f,51.01529f,4.590216f},{-619.4323f,2268.523f,51.01530f,4.590216f},
        {-524.2480f,2211.920f,62.90960f,3.141592f}};
    bool introDone=false;
    uint32_t waveCounter=0,barrierMs=1000;
    uint64_t darnavanGuid=0; // 4.1636
    using LocalBossAI::LocalBossAI;
    void reset() override {
        waveCounter=0;
        LocalBossAI::reset();
        if(engaged()||me().dead)return;
        me().npcMana=me().npcMaxMana;
        events.setPhase(kPhaseOne);
        setCombatMovement(false);
        doCastSelf(kShadowChanneling);
    }
    void justEngagedWith(uint64_t who) override {
        if(bossState(icc::kBossMarrowgar)!=kLocalBossDone){(void)who;enterEvadeModeOf(me());return;} // CheckRequiredBosses
        _justEngagedWith();
        events.reset();
        events.setPhase(kPhaseOne);
        events.schedule(evBerserk,600000);
        events.schedule(evDeathAndDecay,10000);
        if(spawnMode()!=0)events.schedule(evDominateMind,30000); // 4.1900 GetDifficulty() != RAID_DIFFICULTY_10MAN_NORMAL
        events.schedule(evShadowBolt,2000,0,kPhaseOne);
        events.schedule(evSummonWaveP1,5000,0,kPhaseOne);
        events.schedule(evEmpowerCultist,urand(20000,30000),0,kPhaseOne);
        talk(kSayAggro);
        removeAurasDueToSpell(kShadowChanneling);
        setCombatMovement(false);holdChase(true);
        barrierMs=1000;
    }
    bool phaseOne() const {return events.isInPhase(kPhaseOne)&&events.phaseMask();}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(!phaseOne()||damage<me().npcMana)return;
        for(const auto& e:me().threat)if(e.guid)modifyThreatByPercent(e.guid,-100);
        talk(kSayPhase2);talk(kEmotePhase2);
        damage-=me().npcMana;me().npcMana=0;
        events.setPhase(kPhaseTwo);
        setCombatMovement(true);holdChase(false);
        events.schedule(evFrostbolt,urand(10000,12000),0,kPhaseTwo);
        events.schedule(evFrostboltVolley,urand(19000,21000),0,kPhaseTwo);
        events.schedule(evTouch,urand(6000,9000),0,kPhaseTwo);
        events.schedule(evSummonShade,urand(12000,15000),0,kPhaseTwo);
        if(isHeroic())events.schedule(evSummonWaveP2,45000,0,kPhaseTwo); // 4.1871 IsHeroic(): EVENT_SUMMON_WAVE_P2 (the taunt immunity is not kept)
    }
    /// Mana Barrier's periodic tick (carried): the missing health back, the same amount off her mana.
    void manaBarrier(uint32_t diff) {
        if(!phaseOne())return;
        if(barrierMs>diff){barrierMs-=diff;return;}
        barrierMs=1000;
        auto& m=me();
        const uint32_t missing=m.maxHealth>m.health?m.maxHealth-m.health:0;
        if(!missing)return;
        m.health=m.maxHealth;
        m.npcMana=m.npcMana>missing?m.npcMana-missing:0;
    }
    void doAction(int32_t action) override {
        if(action!=0)return; // ACTION_START_INTRO
        if(introDone||engaged()||me().dead)return;
        introDone=true;
        talk(kSayIntro1);
        events.setPhase(kPhaseIntro);
        events.schedule(evIntro2,11000,0,kPhaseIntro);events.schedule(evIntro3,21000,0,kPhaseIntro);
        events.schedule(evIntro4,31500,0,kPhaseIntro);events.schedule(evIntro5,39500,0,kPhaseIntro);
        events.schedule(evIntro6,48500,0,kPhaseIntro);events.schedule(evIntro7,58000,0,kPhaseIntro);
    }
    void summonCultist(uint32_t entry_,const float* pos) {
        if(!summon(entry_,pos[0],pos[1],pos[2],pos[3],kLocalSummonCorpseTimed,10000))return;
        if(auto* t=summon(icc::kWorldTrigger,pos[0],pos[1],pos[2],pos[3],kLocalSummonTimed,2000)) {
            g.npcSetUnitFlags(*t,kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,true);
            castSpellBy(*t,0,kTeleportVisual,true);
        }
    }
    void summonWaveP1() {
        static constexpr uint32_t kEntries[2]={icc::kCultFanatic,icc::kCultAdherent};
        const uint8_t i=uint8_t(waveCounter&1u),o=uint8_t(i^1u);
        // the first add replaced with Darnavan if the weekly quest is Deprogramming (QUEST_DEPROGRAMMING_10).
        summonCultist(waveCounter||g.icecrownCitadelWeekly[me().instanceId]!=24869u?kEntries[i]:raidMode<uint32_t>(38472u,38485u,38472u,38485u),kSummonPos[i*3]);
        summonCultist(kEntries[o],kSummonPos[i*3+1]);
        summonCultist(kEntries[i],kSummonPos[i*3+2]);
        if(is25ManRaid()) { // 4.1871 Is25ManRaid(): the other door's three and one at the far position
            summonCultist(kEntries[o],kSummonPos[o*3]);
            summonCultist(kEntries[i],kSummonPos[o*3+1]);
            summonCultist(kEntries[o],kSummonPos[o*3+2]);
            summonCultist(kEntries[urand(0,1)],kSummonPos[6]);
        }
        ++waveCounter;
    }
    /// 4.1871 SummonWaveP2 (heroic phase two): 25 player three by a door in turn, 10 player one at the far position.
    void summonWaveP2() {
        static constexpr uint32_t kEntries[2]={icc::kCultFanatic,icc::kCultAdherent};
        if(is25ManRaid()) {
            const uint8_t i=uint8_t(waveCounter&1u);
            summonCultist(kEntries[i],kSummonPos[i*3]);summonCultist(kEntries[i^1u],kSummonPos[i*3+1]);summonCultist(kEntries[i],kSummonPos[i*3+2]);
        } else summonCultist(kEntries[urand(0,1)],kSummonPos[6]);
        ++waveCounter;
    }
    void justSummoned(LocalRealmNpc& s) override {
        if(s.entry==icc::kWorldTrigger)return;
        if(s.entry==38472u||s.entry==38485u)darnavanGuid=s.guid; // 4.1636 NPC_DARNAVAN (4.1899 RAID_MODE 10 / 25)
        else summons.push_back(s.guid);
        uint64_t target=0;
        if(s.entry==icc::kVengefulShade) {
            float best=250.f*250.f;
            for(auto* p:icc::instancePlayers(*this))if(p->guid!=victim()&&g.npcCanAttack(*p,s)) {
                const float d=distance2(p->x,p->y,p->z,s.x,s.y,s.z);if(d<best){best=d;target=p->guid;}
            }
        } else target=selectTarget(Select::Random,0,0.f,true);
        if(target)attackStart(s,target);
        if(auto* ai=g.ensureCreatureAI(s,players()))if(ai->entry==icc::kVengefulShade)ai->setData(1,uint32_t(target)),ai->setData(2,uint32_t(target>>32));
    }
    void empowerCultist() {
        std::vector<LocalRealmNpc*> list;
        for(const auto id:summons)if(auto* c=g.npc(id);icc::alive(c)&&(c->entry==icc::kCultFanatic||c->entry==icc::kCultAdherent))list.push_back(c);
        if(list.empty())return;
        auto* c=list[urand(0,uint32_t(list.size()-1))];
        const uint64_t cg=c->guid;const bool fanatic=c->entry==icc::kCultFanatic;
        if(urand(0,1)) {
            castSpell(cg,kDarkMartyrdomT);
            if(auto* cc=g.npc(cg))doActionOf(*cc,1); // SpellHit(SPELL_DARK_MARTYRDOM_T)
        } else {
            castSpell(cg,fanatic?kDarkTransformationT:kDarkEmpowermentT,true);
            talk(fanatic?kSayDarkTransformation:kSayDarkEmpowerment);
            if(auto* cc=g.npc(cg))doActionOf(*cc,2); // SpellHit(SPELL_DARK_TRANSFORMATION_T / SPELL_DARK_EMPOWERMENT_T)
        }
    }
    void summonShade() {
        // the count: 25 player normal 2, 25 player heroic 3, else 1 (distinct non-tank targets).
        const uint32_t count=is25ManRaid()?(isHeroic()?3u:2u):1u;
        std::vector<uint64_t> picked;
        for(uint32_t n=0;n<count*4&&picked.size()<count;++n) {
            const uint64_t t=selectTarget(Select::Random,0,0.f,true,false);
            if(!t)break;
            if(std::find(picked.begin(),picked.end(),t)!=picked.end())continue;
            picked.push_back(t);
            float x,y,z;if(!unitPosition(t,x,y,z))continue;
            const float a=float(urand(0,6283))/1000.f,r=float(urand(0,12000))/1000.f;
            summon(icc::kVengefulShade,x+r*std::cos(a),y+r*std::sin(a),z,a,kLocalSummonTimed,30000);
        }
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSayKill);}
    void justDied(uint64_t killer) override {
        talk(kSayDeath);
        // Darnavan alive: rescued, and his credit to the killer's group members on its map (or the killer alone).
        if(auto* d=g.npc(darnavanGuid);icc::alive(d)) {
            doActionOf(*d,1);
            if(auto* owner=playerUnit(killer)) {
                const auto group=g.partyOf(owner->guid);
                for(auto* m:players())if(m&&(m==owner||(group&&g.partyOf(m->guid)==group&&m->mapId==owner->mapId&&m->instanceId==owner->instanceId)))
                    g.npcKillCredit(*m,raidMode<uint32_t>(39091u,39092u,39091u,39092u)); // NPC_DARNAVAN_CREDIT (4.1899 RAID_MODE)
            }
        }
        _justDied();
    }
    void updateAI(uint32_t diff) override {
        const bool intro=events.isInPhase(kPhaseIntro)&&events.phaseMask()==1u;
        if(!updateVictim()&&!intro)return;
        events.update(diff);
        if(!intro)manaBarrier(diff);
        if(casting()&&!intro)return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evIntro2:talk(kSayIntro2);break;
                case evIntro3:talk(kSayIntro3);break;
                case evIntro4:talk(kSayIntro4);break;
                case evIntro5:talk(kSayIntro5);break;
                case evIntro6:talk(kSayIntro6);break;
                case evIntro7:talk(kSayIntro7);events.setPhase(kPhaseOne);break;
                case evBerserk:doCastSelf(icc::kBerserk,true);talk(kSayBerserk);break;
                case evDeathAndDecay:doCastRandomTarget(kDeathAndDecay,0,0.f,false);events.repeat(urand(22000,30000));break;
                case evDominateMind: {
                    talk(10); // SAY_DOMINATE_MIND
                    std::vector<LocalRealmPlayer*> valid;
                    for(auto* p:icc::instancePlayers(*this)) {
                        if(p->dead||p->guid==victim()||distance2(p->x,p->y,0.f,me().x,me().y,0.f)>=150.f*150.f)continue;
                        bool ok=true;
                        for(const auto id:summons)if(auto* c=g.npc(id);c&&!c->dead&&c->targetGuid==p->guid){ok=false;break;}
                        if(ok)valid.push_back(p);
                    }
                    for(size_t i=valid.size();i>1;--i)std::swap(valid[i-1],valid[urand(0,uint32_t(i-1))]);
                    for(uint32_t i=0,n=raidMode<uint32_t>(0,1,1,3);i<n&&i<valid.size();++i)holdPlayer(*valid[i],71289,12000); // RAID_MODE<uint8>(0, 1, 1, 3)
                    events.repeat(urand(40000,45000));
                    break;
                }
                case evShadowBolt:doCastRandomTarget(kShadowBolt,0,0.f,false);events.repeat(2100);break;
                case evSummonWaveP1:summonWaveP1();events.repeat(isHeroic()?45000:60000);break; // 4.1871 IsHeroic() ? 45s : 60s
                case evSummonWaveP2:summonWaveP2();events.repeat(45000);break;
                case evEmpowerCultist:empowerCultist();events.repeat(urand(18000,25000));break;
                case evFrostbolt:doCastVictim(kFrostbolt);events.repeat(12000);break;
                case evFrostboltVolley:doCastAOE(kFrostboltVolley);events.repeat(urand(13000,15000));break;
                case evTouch:doCastVictim(kTouchOfInsignificance);events.repeat(urand(6000,9000));break;
                case evSummonShade:summonShade();events.repeat(12000);break;
                default:break;
            }
            if(casting()&&!intro)return;
        }
        if(intro||phaseOne())return; // HasAura(SPELL_MANA_BARRIER): no melee
        doMeleeAttackIfReady();
    }
};

/// 4.1579 npc_cult_fanatic / npc_cult_adherent: the shared Dark Martyrdom of both (EVENT_SPELL_CULTIST_DARK_MARTYRDOM and its
/// revive). Deviation: Dark Martyrdom 71236 / 70903 is refused - its 4 s cast is the cultist standing still, then every
/// character within 15 yd takes its 12000 shadow and nature; the transform of its aura is the revive's UpdateEntry.
struct PortCultistBase : LocalCreatureAI {
    enum : uint32_t { kPermanentFeignDeath=70628, kClearAllDebuffs=34098, kFullHeal=17683 };
    enum : uint32_t { evMartyrdomDone=50, evMartyrdom=51, evTransformDone=53 };
    bool martyr=false,feigned=false;
    uint32_t reviveMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    virtual void scheduleOwn()=0;
    virtual uint32_t reanimatedEntry() const=0;
    virtual uint32_t determination() const=0;
    virtual uint32_t martyrdomSpell() const=0;
    virtual void transform()=0;
    void reset() override {events.reset();scheduleOwn();}
    void justEngagedWith(uint64_t) override {doZoneInCombat();}
    void mechanicImmune(bool apply) {
        for(const uint32_t mech:{5u,26u,14u,9u,12u,2u,17u,10u,13u,24u,1u})applyMechanicImmunity(mech,apply);
    }
    void doAction(int32_t action) override {
        if(action==1&&!martyr) { // SpellHit(SPELL_DARK_MARTYRDOM_T)
            martyr=true;
            setReactState(0);interruptNonMeleeSpells();mechanicImmune(true);stopMoving();holdChase(true);
            events.schedule(evMartyrdomDone,4000);
        } else if(action==2) transform(); // SpellHit(SPELL_DARK_TRANSFORMATION_T / SPELL_DARK_EMPOWERMENT_T)
    }
    void martyrdomDone() {
        const auto& m=me();
        for(auto* p:icc::instancePlayers(*this))if(distance2(p->x,p->y,p->z,m.x,m.y,m.z)<=15.f*15.f)icc::carriedDamage(*this,*p,martyrdomSpell(),40,12000);
        mechanicImmune(false);
        events.schedule(evMartyrdom,5);
    }
    void martyrdom() {
        castSpell(guid,kPermanentFeignDeath,true);castSpell(guid,kClearAllDebuffs,true);castSpell(guid,kFullHeal,true);
        setUnitFlag(kLocalUnitFlagStunned|kLocalUnitFlagNotSelectable,true);
        feigned=true;
        events.reset();scheduleOwn();
        reviveMs=6000; // EVENT_CULTIST_DARK_MARTYRDOM_REVIVE
    }
    /// The feigned death: its events keep running (none is due before the revive), nothing else.
    void feignedUpdate(uint32_t diff) {
        events.update(diff);
        if(reviveMs>diff){reviveMs-=diff;return;}
        reviveMs=0;revive();
    }
    void revive() {
        removeAurasDueToSpell(kPermanentFeignDeath);
        setUnitFlag(kLocalUnitFlagStunned|kLocalUnitFlagNotSelectable,false);
        feigned=false;martyr=false;
        setReactState(2);holdChase(false);
        const uint32_t det=determination();
        updateEntry(reanimatedEntry());
        doZoneInCombat();
        castSpell(guid,det);
        for(auto* l:creaturesWithEntry(icc::kDeathwhisper))if(!l->dead)talkOf(*l,13); // SAY_ANIMATE_DEAD
    }
    /// The shared events; false when the event is the cultist's own.
    bool sharedEvent(uint32_t id) {
        switch(id) {
            case evMartyrdomDone:martyrdomDone();return true;
            case evMartyrdom:martyrdom();return true;
            default:return false;
        }
    }
};

// port 37890 npc_cult_fanatic Northrend/IcecrownCitadel/boss_lady_deathwhisper.cpp
// port 38009 npc_cult_fanatic Northrend/IcecrownCitadel/boss_lady_deathwhisper.cpp
// port 38135 npc_cult_fanatic Northrend/IcecrownCitadel/boss_lady_deathwhisper.cpp
/// 4.1579 npc_cult_fanatic (ScriptedAI) for the Cult Fanatic and its Reanimated / Deformed forms: zone combat; Necrotic
/// Strike at 10-12 s (11-13 s), Shadow Cleave at 14-16 s (9.5-11 s), Vampiric Might at 20-27 s (20-27 s). Dark
/// Transformation (Lady Deathwhisper's DoAction): Dark Transformation cast, then UpdateEntry to the Deformed Fanatic. Dark
/// Martyrdom: see PortCultistBase; it revives as the Reanimated Fanatic with Fanatic's Determination and her line.
/// Deviation: Vampiric Might 70674 (spell_deathwhisper_vampiric_might) is refused and not cast.
struct PortCultFanatic : PortCultistBase {
    enum : uint32_t { kNecroticStrike=70659, kShadowCleave=70670, kDarkTransformation=70900, kFanaticsDetermination=71235,
                      kDarkMartyrdomCarried=71236 };
    enum : uint32_t { evNecroticStrike=1, evShadowCleave=2 };
    using PortCultistBase::PortCultistBase;
    void scheduleOwn() override {events.schedule(evNecroticStrike,urand(10000,12000));events.schedule(evShadowCleave,urand(14000,16000));}
    uint32_t reanimatedEntry() const override {return icc::kReanimatedFanatic;}
    uint32_t determination() const override {return kFanaticsDetermination;}
    uint32_t martyrdomSpell() const override {return kDarkMartyrdomCarried;}
    void transform() override {interruptNonMeleeSpells();doCastSelf(kDarkTransformation);events.schedule(evTransformDone,2500);}
    void updateAI(uint32_t diff) override {
        if(feigned){feignedUpdate(diff);return;}
        if(!updateVictim()&&!martyr)return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            if(sharedEvent(id)){if(feigned)return;continue;}
            switch(id) {
                case evTransformDone:updateEntry(icc::kDeformedFanatic);break; // SpellHit(SPELL_DARK_TRANSFORMATION)
                case evNecroticStrike:doCastVictim(kNecroticStrike);events.repeat(urand(11000,13000));break;
                case evShadowCleave:doCastVictim(kShadowCleave);events.repeat(urand(9500,11000));break;
                default:break;
            }
            if(casting())return;
        }
        if(martyr)return;
        doMeleeAttackIfReady();
    }
};

// port 37949 npc_cult_adherent Northrend/IcecrownCitadel/boss_lady_deathwhisper.cpp
// port 38010 npc_cult_adherent Northrend/IcecrownCitadel/boss_lady_deathwhisper.cpp
// port 38136 npc_cult_adherent Northrend/IcecrownCitadel/boss_lady_deathwhisper.cpp
/// 4.1579 npc_cult_adherent (ScriptedAI) for the Cult Adherent and its Reanimated / Empowered forms: zone combat; Frost Fever
/// at 10-12 s (9-13 s), Deathchill Bolt (the Empowered Adherent: Deathchill Blast) at 14-16 s (9-13 s), Curse of Torpor at
/// 14-16 s (9-13 s) on a random character other than its victim, Shroud of the Occult at 32-39 s (27-32 s). Dark
/// Empowerment (Lady Deathwhisper's DoAction): Dark Empowerment cast, then UpdateEntry to the Empowered Adherent. Dark
/// Martyrdom: see PortCultistBase; it revives as the Reanimated Adherent with Adherent's Determination and her line.
/// Deviations:
///  * Frost Fever 67767 and Curse of Torpor 71237 are refused and not cast.
///  * Deathchill Blast 70906 is refused: after its 2 s cast every character within 10 yd of the victim takes 9250-10750
///    shadow and frost (its trigger 70905 is not cast).
struct PortCultAdherent : PortCultistBase {
    enum : uint32_t { kDeathchillBolt=70594, kDeathchillBlastCarried=70906, kShroudOfTheOccult=70768, kDarkEmpowerment=70901,
                      kAdherentsDetermination=71234, kDarkMartyrdomCarried=70903 };
    enum : uint32_t { evDeathchill=1, evShroud=2, evBlastDone=3 };
    uint64_t blastTarget=0;
    using PortCultistBase::PortCultistBase;
    void scheduleOwn() override {events.schedule(evDeathchill,urand(14000,16000));events.schedule(evShroud,urand(32000,39000));}
    uint32_t reanimatedEntry() const override {return icc::kReanimatedAdherent;}
    uint32_t determination() const override {return kAdherentsDetermination;}
    uint32_t martyrdomSpell() const override {return kDarkMartyrdomCarried;}
    void transform() override {interruptNonMeleeSpells();doCastSelf(kDarkEmpowerment);events.schedule(evTransformDone,2000);}
    void deathchillBlast() {
        auto* v=playerUnit(blastTarget);if(!v)return;
        for(auto* p:icc::instancePlayers(*this))if(distance2(p->x,p->y,p->z,v->x,v->y,v->z)<=100.f)icc::carriedDamage(*this,*p,kDeathchillBlastCarried,48,9250,10750);
    }
    void updateAI(uint32_t diff) override {
        if(feigned){feignedUpdate(diff);return;}
        if(!updateVictim()&&!martyr)return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            if(sharedEvent(id)){if(feigned)return;continue;}
            switch(id) {
                case evTransformDone:updateEntry(icc::kEmpoweredAdherent);break; // SpellHit(SPELL_DARK_EMPOWERMENT)
                case evDeathchill:
                    if(me().entry==icc::kEmpoweredAdherent){blastTarget=victim();holdChase(true);events.schedule(evBlastDone,2000);}
                    else doCastVictim(kDeathchillBolt);
                    events.repeat(urand(9000,13000));
                    break;
                case evBlastDone:holdChase(false);deathchillBlast();break;
                case evShroud:doCastSelf(kShroudOfTheOccult);events.repeat(urand(27000,32000));break;
                default:break;
            }
            if(casting())return;
        }
        if(martyr)return;
        doMeleeAttackIfReady();
    }
};

// port 38222 npc_vengeful_shade Northrend/IcecrownCitadel/boss_lady_deathwhisper.cpp
/// 4.1579 npc_vengeful_shade (ScriptedAI): rooted for 2 s, then zone combat; it fixes on the first character it is told to
/// attack and is gone when its victim is another; when its blow lands, Vengeful Blast and it is gone 0.5 s later. It never
/// evades and ignores characters in sight.
/// Deviation: Vengeful Blast Passive 71494 (its melee proc) is not applied; the port casts Vengeful Blast 71544 at its target
/// at its first swing in melee range (see LocalSwingWatch: a missed swing counts too).
struct PortVengefulShade : LocalCreatureAI {
    enum : uint32_t { kVengefulBlast=71544 };
    uint32_t lo=0,hi=0,unrootMs=2000,despawnMs=0;
    bool haveLo=false,haveHi=false;
    uint64_t target=0;
    LocalSwingWatch swing;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setCombatMovement(false);}
    void setData(uint32_t id,uint32_t v) override {
        if(id==1){lo=v;haveLo=true;}else if(id==2){hi=v;haveHi=true;}
        if(haveLo&&haveHi&&!target) {
            target=(uint64_t(hi)<<32)|lo;
            resetAllThreat();addThreat(target,1000000000ull);me().targetGuid=target;
        }
    }
    void enterEvadeMode() override {}
    void updateAI(uint32_t diff) override {
        auto& m=me();
        if(despawnMs){if(despawnMs>diff)despawnMs-=diff;else{despawnMs=0;despawnOrUnsummon(m);}return;}
        if(unrootMs) {
            if(unrootMs>diff){unrootMs-=diff;return;}
            unrootMs=0;setCombatMovement(true);setInCombatWithZone();
        }
        if(!target||m.targetGuid!=target){despawnOrUnsummon(m);return;}
        if(swing.swung(m)&&withinMeleeRange(target)) {
            castSpell(target,kVengefulBlast,true);
            stopMoving();setUnitFlag(kLocalUnitFlagStunned,true);despawnMs=500;
            return;
        }
        doMeleeAttackIfReady();
    }
};


// port 38485 npc_darnavan Northrend/IcecrownCitadel/boss_lady_deathwhisper.cpp
// port 38472 npc_darnavan Northrend/IcecrownCitadel/boss_lady_deathwhisper.cpp
/// 4.1636 npc_darnavan (ScriptedAI): Lady Deathwhisper's first cultist of her first wave when the instance's weekly quest is
/// Deprogramming (icecrownCitadelWeekly). Reset: Bladestorm at 10 s (90-100 s), Intimidating Shout at 20-25 s (90-120 s),
/// Mortal Strike at 25-30 s on his victim (15-30 s), Sunder Armor at 5-8 s (3-7 s); a Charge at a victim out of melee range
/// (again 20 s later) and a Shattering Throw at a victim immune to physical damage (again 30 s later). At his engage: zone
/// combat and his aggro line. His death fails Deprogramming for the killer and the members of its group on the map. Lady
/// Deathwhisper's death with him alive (DoAction 1): all auras gone, friendly, threat and combat cleared, passive, his rescued
/// line, and 10 s later he walks to the room's exit point (SummonPositions[6]) and is gone on arrival.
/// Deviations: Intimidating Shout (65930: its effects are not ones the creature spell runtime decodes) is not cast - its
/// event still takes its turn and reschedules (90-120 s); Shattering Throw (65940: a spell link / C++ special case the
/// creature spell runtime refuses) is not cast, so a victim immune to physical damage is not shattered.
struct PortDarnavan : LocalCreatureAI {
    enum : uint32_t { kBladestorm=65947, kCharge=65927, kMortalStrike=65926,
                      kSunderArmor=65936, kPointDespawn=1 };
    enum : uint8_t { kSayAggro=0, kSayRescued=1 };
    uint32_t bladestormMs=0,shoutMs=0,mortalMs=0,sunderMs=0,chargeMs=0,moveMs=0;
    bool canCharge=true,rescued=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        if(rescued)return;
        bladestormMs=10000;shoutMs=urand(20000,25000);mortalMs=urand(25000,30000);sunderMs=urand(5000,8000);
        chargeMs=0;canCharge=true;
    }
    void justEngagedWith(uint64_t) override {doZoneInCombat();talk(kSayAggro);}
    void justDied(uint64_t killer) override {
        auto* owner=playerUnit(killer);if(!owner)return; // GetCharmerOrOwnerPlayerOrPlayerItself
        std::vector<LocalRealmPlayer*> members{owner};
        if(const auto group=g.partyOf(owner->guid))for(auto* m:players())
            if(m&&m!=owner&&g.partyOf(m->guid)==group&&m->mapId==owner->mapId&&m->instanceId==owner->instanceId)members.push_back(m);
        const uint32_t quest=raidMode<uint32_t>(24869,24875,24869,24875); // 4.1899 QUEST_DEPROGRAMMING RAID_MODE
        for(auto* m:members)if(localQuestIncomplete(*m,quest))
            g.pendingScriptCommits.push_back({m->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|quest,0,1}); // FailQuest
    }
    void doAction(int32_t action) override {
        if(action!=1||rescued||me().dead)return; // Lady Deathwhisper's JustDied with Darnavan alive
        rescued=true;
        removeAllAuras();setFaction(35);resetAllThreat();self->targetGuid=0;setReactState(0); // FACTION_FRIENDLY, CombatStop
        talk(kSayRescued);
        moveMs=10000; // DaranavanMoveEvent
    }
    void movementInform(uint32_t,uint32_t id) override {if(id==kPointDespawn&&rescued)despawnOrUnsummon(me());}
    /// EventMap: every timer runs down each update; one due event executes per update (ExecuteEvent).
    static void tick(uint32_t& t,uint32_t diff){if(t)t=t>diff?t-diff:1u;}
    static bool ready(uint32_t& t){if(t!=1u)return false;t=0;return true;}
    void updateAI(uint32_t diff) override {
        if(rescued) {
            tick(moveMs,diff);
            if(ready(moveMs))movePoint(kPointDespawn,-524.2480f,2211.920f,62.90960f); // SummonPositions[6]
            return;
        }
        if(!updateVictim())return;
        for(auto* t:{&bladestormMs,&shoutMs,&mortalMs,&sunderMs,&chargeMs})tick(*t,diff);
        if(casting())return;
        const uint64_t v=victim();
        if(canCharge&&v&&!withinMeleeRange(v)){castSpell(v,kCharge);canCharge=false;chargeMs=20000;return;}
        if(ready(chargeMs))canCharge=true;
        else if(ready(bladestormMs)){doCastSelf(kBladestorm);bladestormMs=urand(90000,100000);}
        else if(ready(shoutMs)){shoutMs=urand(90000,120000);} // Intimidating Shout 65930 not cast (deviation, see above)
        else if(ready(mortalMs)){if(v)castSpell(v,kMortalStrike);mortalMs=urand(15000,30000);}
        else if(ready(sunderMs)){if(v)castSpell(v,kSunderArmor);sunderMs=urand(3000,7000);}
        doMeleeAttackIfReady();
    }
};

// ================================================================ Deathbringer Saurfang

/// 4.1579 Deathbringer Saurfang's Mark of the Fallen Champion holders, per instance.
std::unordered_map<uint32_t,std::vector<uint64_t>> iccFallenChampionMarks;

// port 37813 boss_deathbringer_saurfang Northrend/IcecrownCitadel/boss_deathbringer_saurfang.cpp
/// 4.1579 boss_deathbringer_saurfang (BossAI). Reset: immune to everyone, defensive, no Blood Power, his passives, the marks
/// gone. Until High Overlord Saurfang's intro is done (ACTION_INTRO_DONE) he enters no combat. At the pull: zone combat, his
/// aggro line, Blood Beasts at 30 s (40 s; two, with their line), Berserk at 8 min with its line, Boiling Blood at 15.5 s
/// (15-20 s), Blood Nova at 17 s (20-25 s), Rune of Blood at 20 s (20-25 s) on his victim. At 31 % Frenzy with its line.
/// When his Blood Power is full (checked every 3 s, Blood Link's periodic dummy): Mark of the Fallen Champion on a random
/// character other than his victim not already marked, with its line, and his Blood Power back to 0. His summons attack a
/// random character other than his victim. At his death the death line, the marks removed and High Overlord Saurfang's
/// outro (ACTION_START_OUTRO); at his evade the High Overlord's ACTION_EVADE. A slay line on characters.
/// Deviations:
///  * His Blood Power (POWER_ENERGY, 0-100) is the port's own count (no energy bar is shown): Blood Link 72178 / 72176 /
///    72202 (spell_deathbringer_blood_link_aura and the blood beasts' 72176) are refused - each of his melee swings (see
///    LocalSwingWatch: a missed one counts too) and each Boiling Blood tick gives 1, each character Blood Nova hits 2, each
///    blood beast swing 3. Blood Power 72371 (its scale and damage-done percent by his energy) is refused and not applied.
///  * Mark of the Fallen Champion 72293 / 72256 is refused: a marked character takes 72255's 4275-4725 physical at each of his
///    swings (every marked character, as the proc's area does), and when a marked character dies he regains 5 % of his
///    health (72260). The marks are not shown.
///  * Boiling Blood 72385 (spell_deathbringer_boiling_blood) is refused: one random character within 100 yd other than his
///    victim takes 5000 physical every 3 s for 15 s.
///  * Blood Nova 72378 (spell_deathbringer_blood_nova_targeting, its force cast) is refused: the port picks the reference's
///    target (a random one of the characters at 12 yd or more, at least the four farthest) and casts Blood Nova 72380 at it.
///  * Summon Blood Beast 72172 / 72173 are refused: the port summons the two beasts 7 yd behind-right and in front-right of
///    him (the spells' TARGET_DEST_CASTER_BACK_RIGHT / FRONT_RIGHT) for 300 s; Resistant Skin 72723 is refused and not
///    applied.
///  * 4.1899 heroic: EVENT_BLOOD_BEAST_SCENT_OF_BLOOD 10 s after each summon - EMOTE_SCENT_OF_BLOOD and ACTION_GAIN_SCENT_OF_BLOOD
///    on his summons; a Blood Beast then casts Scent of Blood 72769, carried as its triggered 72771's +300 % damage done for
///    10 s (a creature buff of the port's); the beast's 80 % slow is not carried.
///  * CheckRequiredBosses would need the Icecrown Gunship Battle done, which the local realm cannot run: it is not checked.
///    His transport check (a character on a transport makes him evade) is not made: the realm's characters ride no
///    transport in his room.
struct PortDeathbringerSaurfang : LocalBossAI {
    enum : uint8_t { kSayIntroHorde2=4, kSayIntroHorde4=5, kSayIntroHorde9=6, kSayAggro=7, kSayMark=8, kSayBloodBeasts=9,
                     kSayKill=10, kSayFrenzy=11, kSayBerserk=12, kSayDeath=13, kEmoteScentOfBlood=14 };
    enum : uint32_t { kRuneOfBloodS=72408, kRuneOfBlood=72410, kFrenzy=72737, kBloodNova=72380, kGripOfAgony=70572,
                      kMarkCarried=72293, kMarkDamageCarried=72255, kBoilingBloodCarried=72385 };
    enum : uint32_t { evBerserk=18, evSummonBloodBeast=19, evBoilingBlood=20, evBloodNova=21, evRuneOfBlood=22, evScentOfBlood=23 };
    static constexpr uint32_t kPointSaurfang=3781300;
    uint32_t fallenChampionCastCount=0; // 4.1899 _fallenChampionCastCount
    /// 4.1899 GetData: DATA_MADE_A_MESS (45374613) - fewer than RAID_MODE(3, 5) marks; FALLEN_CHAMPION_CAST_COUNT (2).
    uint32_t getData(uint32_t type) override {
        if(type==45374613u)return fallenChampionCastCount<raidMode<uint32_t>(3,5,3,5)?1u:0u;
        return type==2?fallenChampionCastCount:0u;
    }
    static constexpr int32_t kActionStartOutro=-3781303, kActionIntroDone=-3781305, kActionEvade=-3781306, kActionAddPower=-3781399,
                             kActionGainScentOfBlood=-3781307;
    struct Dot { uint64_t target; uint32_t nextMs, leftMs; };
    std::vector<Dot> boiling;
    bool introDone=false,frenzied=false;
    uint32_t bloodPower=0,linkTickMs=3000;
    LocalSwingWatch swing;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        if(engaged()||me().dead)return;
        setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
        setReactState(1);
        introDone=false;frenzied=false;bloodPower=0;linkTickMs=3000;boiling.clear();fallenChampionCastCount=0;
        doCastSelf(kRuneOfBloodS,true);
        removeAurasDueToSpell(icc::kBerserk);removeAurasDueToSpell(kFrenzy);
        g.iccFallenChampionMarks.erase(me().instanceId);
    }
    void justEngagedWith(uint64_t) override {
        if(!introDone){for(auto& e:me().threat)e={};me().targetGuid=0;return;} // CombatStop
        _justEngagedWith();
        talk(kSayAggro);
        events.reset();
        events.schedule(evSummonBloodBeast,30000);events.schedule(evBerserk,isHeroic()?360000:480000); // 4.1707 IsHeroic() ? 6min : 8min
        events.schedule(evBoilingBlood,15500);events.schedule(evBloodNova,17000);events.schedule(evRuneOfBlood,20000);
        g.iccFallenChampionMarks.erase(me().instanceId);
        bloodPower=0;
    }
    void addPower(uint32_t n){bloodPower=std::min(100u,bloodPower+n);}
    static constexpr int32_t kActionTalkBase=-3781400; // the intro lines High Overlord Saurfang has him say (deathbringer->AI()->Talk)
    void doAction(int32_t action) override {
        if(action==kActionIntroDone)introDone=true;
        else if(action==kActionAddPower)addPower(3); // a blood beast's swing (72176)
        else if(action<=kActionTalkBase&&action>kActionTalkBase-16)talk(uint8_t(kActionTalkBase-action));
    }
    LocalRealmNpc* eventNpc(){for(auto* m:creaturesWithEntry(icc::kHighOverlord))return m;return nullptr;}
    void justDied(uint64_t) override {
        _justDied();
        talk(kSayDeath);
        g.iccFallenChampionMarks.erase(me().instanceId);
        if(auto* h=eventNpc())doActionOf(*h,kActionStartOutro);
    }
    void enterEvadeMode() override {
        _enterEvadeMode();
        if(auto* h=eventNpc())doActionOf(*h,kActionEvade);
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSayKill);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(!frenzied&&healthBelowPct(31)){frenzied=true;doCastSelf(kFrenzy,true);talk(kSayFrenzy);}
    }
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        if(const uint64_t t=selectTarget(Select::Random,0,0.f,true,false))attackStart(s,t);
        doZoneInCombat(&s);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=kPointSaurfang)return;
        if(const auto* d=findNearestGameObject(201825,150.f))setGoState(d,1); // GO_SAURFANG_S_DOOR closed
    }
    std::vector<uint64_t>& marks(){return g.iccFallenChampionMarks[me().instanceId];}
    void markOfTheFallenChampion() {
        const auto& list=marks();
        uint64_t t=0;
        std::vector<uint64_t> cand;
        for(const auto& e:me().threat) {
            auto* p=playerUnit(e.guid);
            if(!p||p->dead||!p->health||p->guid==victim()||std::find(list.begin(),list.end(),p->guid)!=list.end())continue;
            cand.push_back(p->guid);
        }
        if(cand.empty())return;
        t=cand[urand(0,uint32_t(cand.size()-1))];
        marks().push_back(t);++fallenChampionCastCount;
        talk(kSayMark);
        bloodPower=0;
    }
    /// The marks: their damage at his swing, his 5 % heal at a marked character's death.
    void markTick(bool swung) {
        auto& list=marks();
        for(auto it=list.begin();it!=list.end();) {
            auto* p=playerUnit(*it);
            if(!p){it=list.erase(it);continue;}
            if(p->dead||!p->health) {
                auto& m=me();m.health=std::min<uint32_t>(m.maxHealth,m.health+m.maxHealth/20u); // 72260
                it=list.erase(it);continue;
            }
            if(swung)icc::carriedDamage(*this,*p,kMarkDamageCarried,1,4275,4725);
            ++it;
        }
    }
    void boilingBlood() {
        std::vector<LocalRealmPlayer*> cand;
        for(auto* p:icc::instancePlayers(*this))if(p->guid!=victim()&&distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=100.f*100.f)cand.push_back(p);
        if(cand.empty())return;
        boiling.push_back({cand[urand(0,uint32_t(cand.size()-1))]->guid,3000,15000});
    }
    void boilingTick(uint32_t diff) {
        for(auto& d:boiling) {
            d.leftMs=d.leftMs>diff?d.leftMs-diff:0;
            if(d.nextMs>diff){d.nextMs-=diff;continue;}
            d.nextMs+=3000-diff;
            if(auto* p=playerUnit(d.target);p&&!p->dead){icc::carriedDamage(*this,*p,kBoilingBloodCarried,1,5000);addPower(1);}
        }
        std::erase_if(boiling,[](const Dot& d){return !d.leftMs;});
    }
    /// spell_deathbringer_blood_nova_targeting: a random one of the characters 12 yd or farther, at least the minimum
    /// (10 player 4, 25 player 10) farthest.
    void bloodNova() {
        std::vector<std::pair<float,LocalRealmPlayer*>> list;
        for(auto* p:icc::instancePlayers(*this)) {
            const float d=std::sqrt(distance2(p->x,p->y,p->z,me().x,me().y,me().z));
            if(d<=100.f)list.emplace_back(d,p);
        }
        if(list.empty())return;
        std::sort(list.begin(),list.end(),[](const auto& a,const auto& b){return a.first>b.first;});
        uint32_t atRange=0;
        for(const auto& e:list){if(e.first<12.f)break;++atRange;}
        const uint32_t minTargets=(spawnMode()&1u)?10u:4u; // 4.1900 GetSpawnMode() & 1 ? 10 : 4
        if(atRange<minTargets)atRange=std::min<uint32_t>(uint32_t(list.size()),minTargets);
        auto* t=list[urand(0,atRange-1)].second;
        const float tx=t->x,ty=t->y,tz=t->z;
        if(castSpell(t->guid,kBloodNova,true))
            for(auto* p:icc::instancePlayers(*this))if(distance2(p->x,p->y,p->z,tx,ty,tz)<=144.f)addPower(2);
    }
    void summonBloodBeasts() {
        const float o=me().orientation;
        for(const float a:{o-3.f*float(M_PI)/4.f,o-float(M_PI)/4.f})
            summon(icc::kBloodBeast,me().x+7.f*std::cos(a),me().y+7.f*std::sin(a),me().z,o,kLocalSummonTimed,300000);
        // Is25ManRaid(): the three additional casts 72356-72358 - carried as three more beasts 7 yd away (his left, behind,
        // his right; the spells' own destinations are not read)
        if(is25ManRaid())for(const float a:{o+float(M_PI)/2.f,o+float(M_PI),o-float(M_PI)/2.f})
            summon(icc::kBloodBeast,me().x+7.f*std::cos(a),me().y+7.f*std::sin(a),me().z,o,kLocalSummonTimed,300000);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        boilingTick(diff);
        const bool swung=swing.swung(me())&&withinMeleeRange(victim());
        if(swung)addPower(1);
        markTick(swung);
        if(linkTickMs>diff)linkTickMs-=diff;
        else{linkTickMs=3000;if(bloodPower>=100)markOfTheFallenChampion();}
        if(casting())return;
        if(const uint32_t id=events.execute()) {
            switch(id) {
                case evSummonBloodBeast:
                    summonBloodBeasts();talk(kSayBloodBeasts);events.schedule(evSummonBloodBeast,40000);
                    if(isHeroic())events.schedule(evScentOfBlood,10000); // 4.1899 IsHeroic(): EVENT_BLOOD_BEAST_SCENT_OF_BLOOD
                    break;
                case evScentOfBlood: // summons.DoAction(ACTION_GAIN_SCENT_OF_BLOOD)
                    talk(kEmoteScentOfBlood);
                    for(const auto id:summons)if(auto* b=g.npc(id);b&&!b->dead)doActionOf(*b,kActionGainScentOfBlood);
                    break;
                case evBloodNova:bloodNova();events.schedule(evBloodNova,urand(20000,25000));break;
                case evRuneOfBlood:doCastVictim(kRuneOfBlood);events.schedule(evRuneOfBlood,urand(20000,25000));break;
                case evBoilingBlood:boilingBlood();events.schedule(evBoilingBlood,urand(15000,20000));break;
                case evBerserk:doCastSelf(icc::kBerserk);talk(kSayBerserk);break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 38508 npc_icc_blood_beast Northrend/IcecrownCitadel/boss_deathbringer_saurfang.cpp
/// 4.1579 npc_icc_blood_beast (ScriptedAI): rooted for its first 1.5 s, then an ordinary melee creature.
/// Deviation: Blood Link 72176 (its proc) is refused - each of its swings near its victim gives Deathbringer Saurfang 3
/// Blood Power (his port's count, see LocalSwingWatch: a missed swing counts too). Scent of Blood is heroic only.
struct PortBloodBeast : LocalCreatureAI {
    uint32_t rootMs=1500;
    LocalSwingWatch swing;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setCombatMovement(false);}
    /// 4.1899 ACTION_GAIN_SCENT_OF_BLOOD: Scent of Blood 72769 -> 72771's MOD_DAMAGE_PERCENT_DONE +300 % for 10 s.
    void doAction(int32_t action) override {
        if(action!=PortDeathbringerSaurfang::kActionGainScentOfBlood||me().dead)return;
        auto& buffs=me().npcBuffs;
        std::erase_if(buffs,[](const LocalNpcBuff& b){return b.spellId==72771u;});
        LocalNpcBuff b;b.spellId=72771;b.remainingMs=b.durationMs=10000;b.casterGuid=me().guid;b.damagePct=300;b.damagePctSchool=127;
        buffs.push_back(b);
    }
    void updateAI(uint32_t diff) override {
        if(rootMs){if(rootMs>diff)rootMs-=diff;else{rootMs=0;setCombatMovement(true);}}
        if(!updateVictim())return;
        if(swing.swung(me())&&withinMeleeRange(victim()))
            for(auto* s:creaturesWithEntry(icc::kSaurfang))if(!s->dead)doActionOf(*s,PortDeathbringerSaurfang::kActionAddPower);
        doMeleeAttackIfReady();
    }
};

// port 37187 npc_high_overlord_saurfang_icc Northrend/IcecrownCitadel/boss_deathbringer_saurfang.cpp
/// 4.1579 npc_high_overlord_saurfang_icc (ScriptedAI): gossip while Deathbringer Saurfang is neither done nor in progress
/// (menu 10953, its option 0). ACTION_START_EVENT: his Kor'kron Reavers within 20 yd numbered by distance, gossip off, his
/// first line; Saurfang's door opened, the Deathbringer selectable and running to his spot. Then the reference's timeline:
/// the Deathbringer's line at 5 s, the walk to the first step at 18.5 s, there his line and at 6.5 s the Deathbringer's
/// line, his lines at 15.5 / 29.5 / 43.8 s, at 47 s his line and the charge with his guards, at 48.2 s Grip of Agony and the
/// Deathbringer's line, at 56.7 s the Deathbringer's ACTION_INTRO_DONE - attackable, attacking the nearest character
/// within 100 yd. ACTION_START_OUTRO: back to the ground, his guards gone. ACTION_EVADE: everyone home and reset.
/// Deviations:
///  * Grip of Agony 70572 is cast; its SpellHit (the lift to the choke points) is the port putting him and his guards at
///    the reference's choke positions; flight is not shown.
///  * MoveCharge is a point move at run speed. The Scourge Transporter's flags are not changed.
///  * Only the Horde intro runs (the Alliance's Muradin Bronzebeard and Skybreaker Marines are not spawned here).
///  * The Deathbringer's intro lines are spoken by his own port (DoAction), since the generator does not count a vehicle
///    template as a talker.
struct PortHighOverlordSaurfangIcc : LocalCreatureAI {
    enum : uint8_t { kSayIntroHorde1=0, kSayIntroHorde3=1, kSayIntroHorde5=2, kSayIntroHorde6=3, kSayIntroHorde7=4, kSayIntroHorde8=5 };
    enum : uint32_t { evH2=9, evH3=10, evH4=11, evH5=12, evH6=13, evH7=14, evH8=15, evH9=16, evFinish=17 };
    enum : uint8_t { kPhaseIntroH=2 };
    static constexpr uint32_t kPointFirstStep=3781301,kPointCharge=3781302,kPointChoke=3781303;
    static constexpr int32_t kActionStartEvent=-3781300,kActionCharge=-3781302,kActionDespawn=-3781304;
    static constexpr float kDeathbringerPos[3]={-496.3542f,2211.33f,541.1138f};
    static constexpr float kFirstStepPos[3]={-541.3177f,2211.365f,539.2921f};
    static constexpr float kChargePos[6][3]={{-509.6505f,2211.377f,539.2872f},{-508.7480f,2211.897f,539.2870f},{-509.2929f,2211.411f,539.2870f},
                                             {-506.6607f,2211.367f,539.2870f},{-506.1137f,2213.306f,539.2870f},{-509.0040f,2211.743f,539.2870f}};
    static constexpr float kChokePos[6][3]={{-514.4834f,2211.334f,549.2887f},{-510.1081f,2211.592f,546.3773f},{-513.3210f,2211.396f,551.2882f},
                                            {-507.3684f,2210.353f,545.7497f},{-507.0486f,2212.999f,545.5512f},{-510.7041f,2211.069f,546.5298f}};
    std::vector<uint64_t> guards;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();setNpcFlags(1);setReactState(0);}
    LocalRealmNpc* deathbringer(){for(auto* m:creaturesWithEntry(icc::kSaurfang))return m;return nullptr;}
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return true;
        const uint8_t st=bossState(icc::kBossSaurfang);
        if(st==kLocalBossDone||st==kLocalBossInProgress)return true;
        uint32_t text=0;
        if(const auto* menu=g.gossipMenu(10953);menu&&!menu->texts.empty())text=menu->texts.front().textId;
        sendGossipPage(*p,10953,{0},text,false);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t) override {
        auto* p=playerUnit(player);if(!p)return;
        const uint8_t st=bossState(icc::kBossSaurfang);
        if(st==kLocalBossDone||st==kLocalBossInProgress)return;
        g.gossipClose(*p);
        doAction(kActionStartEvent);
    }
    void doAction(int32_t action) override {
        if(action==kActionStartEvent) {
            if(events.isInPhase(kPhaseIntroH)&&events.phaseMask())return;
            auto* d=deathbringer();
            if(!d||d->smartEvadeRequested)return;
            if(guards.empty()) {
                auto list=creaturesWithEntryInRange(icc::kKorkronReaver,20.f);
                std::sort(list.begin(),list.end(),[&](const auto* a,const auto* b){
                    return distance2(a->x,a->y,a->z,me().x,me().y,me().z)<distance2(b->x,b->y,b->z,me().x,me().y,me().z);});
                for(auto* m:list)guards.push_back(m->guid);
            }
            uint32_t x=1;
            for(const auto id:guards)if(auto* m=g.npc(id))setDataOn(*m,0,x++);
            setNpcFlags(0);
            talk(kSayIntroHorde1);
            events.setPhase(kPhaseIntroH);
            events.schedule(evH2,5000,0,kPhaseIntroH);
            events.schedule(evH3,18500,0,kPhaseIntroH);
            if(const auto* door=findNearestGameObject(201825,150.f))setGoState(door,0); // GO_SAURFANG_S_DOOR open
            const uint64_t dg=d->guid;
            if(auto* dd=g.npc(dg)) {
                g.npcSetUnitFlags(*dd,kLocalUnitFlagNotSelectable,false);
                dd->npcWalking=false;
                g.npcMovePoint(*dd,PortDeathbringerSaurfang::kPointSaurfang,kDeathbringerPos[0],kDeathbringerPos[1],kDeathbringerPos[2]);
            }
        } else if(action==PortDeathbringerSaurfang::kActionStartOutro) {
            movePoint(0,me().x,me().y,539.2917f);
            for(const auto id:guards)if(auto* m=g.npc(id))doActionOf(*m,kActionDespawn);
        } else if(action==PortDeathbringerSaurfang::kActionEvade) {
            auto& m=me();
            nearTeleportTo(m.homeX,m.homeY,m.homeZ,m.orientation);stopMoving();
            enterEvadeModeOf(m);reset();
            for(const auto id:guards)if(auto* gm=g.npc(id)) {
                gm->x=gm->homeX;gm->y=gm->homeY;gm->z=gm->homeZ;g.npcStopMoving(*gm);enterEvadeModeOf(*gm);
            }
        }
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=kPointFirstStep)return;
        me().npcWalking=false;
        talk(kSayIntroHorde3);
        events.schedule(evH4,6500,0,kPhaseIntroH);events.schedule(evH5,15500,0,kPhaseIntroH);
        events.schedule(evH6,29500,0,kPhaseIntroH);events.schedule(evH7,43800,0,kPhaseIntroH);
        events.schedule(evH8,47000,0,kPhaseIntroH);events.schedule(evH9,48200,0,kPhaseIntroH);
        events.schedule(evFinish,56700,0,kPhaseIntroH);
    }
    void talkDeathbringer(uint8_t group){if(auto* d=deathbringer())doActionOf(*d,PortDeathbringerSaurfang::kActionTalkBase-int32_t(group));}
    void updateAI(uint32_t diff) override {
        events.update(diff);
        switch(events.execute()) {
            case evH2:talkDeathbringer(PortDeathbringerSaurfang::kSayIntroHorde2);break;
            case evH3:me().npcWalking=true;movePoint(kPointFirstStep,kFirstStepPos[0],kFirstStepPos[1],kFirstStepPos[2]);break;
            case evH4:talkDeathbringer(PortDeathbringerSaurfang::kSayIntroHorde4);break;
            case evH5:talk(kSayIntroHorde5);break;
            case evH6:talk(kSayIntroHorde6);break;
            case evH7:talk(kSayIntroHorde7);break;
            case evH8:
                talk(kSayIntroHorde8);
                for(const auto id:guards)if(auto* m=g.npc(id))doActionOf(*m,kActionCharge);
                movePoint(kPointCharge,kChargePos[0][0],kChargePos[0][1],kChargePos[0][2]);
                break;
            case evH9:
                if(auto* d=deathbringer()) {
                    castSpellBy(*d,guid,PortDeathbringerSaurfang::kGripOfAgony);
                    talkDeathbringer(PortDeathbringerSaurfang::kSayIntroHorde9);
                }
                // SpellHit(SPELL_GRIP_OF_AGONY): lifted to the choke points
                nearTeleportTo(kChokePos[0][0],kChokePos[0][1],kChokePos[0][2],me().orientation);
                for(size_t i=0;i<guards.size()&&i<5;++i)if(auto* m=g.npc(guards[i])) {
                    g.npcStopMoving(*m);m->x=kChokePos[i+1][0];m->y=kChokePos[i+1][1];m->z=kChokePos[i+1][2];
                }
                break;
            case evFinish:
                if(auto* d=deathbringer()) {
                    doActionOf(*d,PortDeathbringerSaurfang::kActionIntroDone);
                    g.npcSetUnitFlags(*d,kLocalUnitFlagImmuneToPc,false);
                    LocalRealmPlayer* best=nullptr;float bestD=100.f*100.f;
                    for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==d->mapId&&p->instanceId==d->instanceId) {
                        const float dd=distance2(p->x,p->y,p->z,d->x,d->y,d->z);if(dd<=bestD){bestD=dd;best=p;}
                    }
                    if(best)attackStart(*d,best->guid);
                }
                events.setPhase(0);
                break;
            default:break;
        }
    }
};

// port 37920 npc_saurfang_event Northrend/IcecrownCitadel/boss_deathbringer_saurfang.cpp
/// 4.1579 npc_saurfang_event (ScriptedAI) for the Kor'kron Reavers: passive; SetData(0, n) its place (1-5); ACTION_CHARGE
/// its charge to its place; ACTION_DESPAWN gone. Grip of Agony's lift is done by High Overlord Saurfang's port.
/// Deviation: MoveCharge (speed 13) is a point move at run speed.
struct PortSaurfangEvent : LocalCreatureAI {
    uint32_t index=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);}
    void setData(uint32_t type,uint32_t data) override {if(type==0&&data&&data<6)index=data;}
    void doAction(int32_t action) override {
        if(action==PortHighOverlordSaurfangIcc::kActionCharge&&index) {
            me().npcWalking=false;
            const auto* c=PortHighOverlordSaurfangIcc::kChargePos[index];
            movePoint(PortHighOverlordSaurfangIcc::kPointCharge,c[0],c[1],c[2]);
        } else if(action==PortHighOverlordSaurfangIcc::kActionDespawn)despawnOrUnsummon(me());
    }
    void updateAI(uint32_t) override {}
};
