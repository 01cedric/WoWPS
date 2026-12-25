// boss ports: Icecrown Citadel part 3 (map 631) - the Frostwing Halls: boss_sister_svalna with the Impaling Spear
// (icecrown_citadel.cpp), boss_sindragosa with npc_ice_tomb, npc_spinestalker and npc_rimefang_icc (boss_sindragosa.cpp);
// the Frozen Throne: boss_the_lich_king with npc_tirion_fordring_tft, npc_shambling_horror_icc, npc_icc_ice_sphere,
// npc_raging_spirit, npc_valkyr_shadowguard and npc_icc_lk_checktarget for the Vile Spirits (boss_the_lich_king.cpp).
//
// The encounter states and doors are the generated instance tables (instance_icecrown_citadel's DoorData and SetBossNumber).
// What instance_icecrown_citadel adds and is kept here:
//  * CheckRequiredBosses: Sindragosa needs the Lower Spire (Lord Marrowgar, Lady Deathwhisper, Deathbringer Saurfang); the Lich
//    King also the Plagueworks (Festergut, Rotface, Professor Putricide), the Crimson Hall (the Blood Prince Council, Blood-Queen
//    Lana'thel) and Sindragosa; 4.1899 both need Valithria Dreamwalker DONE (CheckFrostwingHalls, her port is
//    local_boss_ports_icc4.inc). Deviations: the Icecrown Gunship Battle (as in parts 1 and 2) and the Sindragosa gauntlet
//    (DATA_SINDRAGOSA_GAUNTLET) are not asked for - neither runs locally, keeping them would make Sindragosa and the Lich King
//    unreachable.
//  * OnUnitDeath of Rimefang and Spinestalker: when both are dead (and Sindragosa is not DONE) Sindragosa is summoned at her
//    spawn point and flies in (ACTION_START_FROSTWYRM); OnUnitDeath of the Frostwing whelps: when a frostwyrm's trash is all
//    dead the frostwyrm flies in. Deviation: the trash of a frostwyrm is not the instance script's stored spawn list but the
//    living Frostwarden Handlers and Frostwing Whelps on its side of the hall (north of y 2484 for Spinestalker, south for
//    Rimefang) - the same creatures, found by position.
// Not kept: the Sindragosa gauntlet's Frostwarden spawns, Crok Scourgebane and the four Argent
// captains of the Svalna gauntlet (npc_crok_scourgebane, npc_argent_captainAI: an escort with captains dying and rising),
// the strangulate vehicle's flight (npc_strangulate_vehicle: the normal and heroic Frostmourne rooms with Terenas, the Spirit
// Warden, Shadow Trap, Harvest Souls and the spirit bombs are kept, 4.1899), the achievements (All You Can Eat, Been Waiting a Long Time for This, Neck-Deep in Vile,
// The Frozen Throne), the Respite for a Tormented Soul and Shadowmourne credits, the weather and music changes, the
// Light's Hammer teleport of a refused pull (the boss only evades) and the 25-man target counts. P20 LAN272 the zone light
// needs nothing: his SetZoneOverrideLight(AREA_THE_FROZEN_THRONE 4859, ...) goes to Map::SendZoneMessage, which compares each
// character's GetZoneId() - Icecrown Citadel 4812, The Frozen Throne's parent in AreaTable.dbc - so no character receives it.
//
// Spells the generator refuses are carried by the ports, each named where it is: the damage of a refused spell is dealt as that
// spell's damage (icc::carriedDamage, the spell's school and its Spell.dbc base points and die sides), at the targets its implicit
// targets would pick, with no aura, slow, knockback, stun or visual of its own.

struct icc3 { // a struct: these helpers are members of LocalGameplay::Impl
static constexpr uint32_t kSindragosa=36853,kSpinestalker=37534,kRimefang=37533,kIceTomb=36980,kFrostwardenHandler=37531,
                          kFrostwingWhelp=37532,kSvalna=37126,kImpalingSpear=38248,kLichKing=36597,kTirion=38995,kShambling=37698,
                          kDrudgeGhoul=37695,kIceSphere=36633,kRagingSpirit=36701,kValkyr=36609,kVileSpirit=37799,kWorldTrigger=22515,
                          kYmirjar[5]={37132,38125,37127,37134,37133};
static constexpr uint32_t kBossPutricide=6,kBossFestergut=4,kBossRotface=5,kBossCouncil=7,kBossLanaThel=8,kBossSvalna=9,
                          kBossValithria=10,kBossSindragosa=11,kBossLichKing=12;
static constexpr uint32_t kBerserk=26662,kBerserk2=47008;
/// CheckFrostwingHalls/CheckLowerSpire for Sindragosa: Valithria DONE, the Lower Spire; without the gauntlet (see the header).
static bool sindragosaReady(LocalCreatureAI& ai){return ai.bossState(kBossValithria)==kLocalBossDone&&icc2::lowerSpireDone(ai);}
/// CheckRequiredBosses(DATA_THE_LICH_KING) without the gunship and the gauntlet.
static bool lichKingReady(LocalCreatureAI& ai) {
    for(const uint32_t b:{kBossFestergut,kBossRotface,kBossPutricide,kBossCouncil,kBossLanaThel,kBossValithria,kBossSindragosa})
        if(ai.bossState(b)!=kLocalBossDone)return false;
    return icc2::lowerSpireDone(ai);
}
/// A point within the creature's facing cone (2D): `halfAngle` either side of its orientation (behind: of the opposite one).
static bool inCone(const LocalRealmNpc& m,float x,float y,float range,float halfAngle,bool behind=false) {
    const float dx=x-m.x,dy=y-m.y;
    if(dx*dx+dy*dy>range*range)return false;
    float a=std::atan2(dy,dx)-(m.orientation+(behind?float(M_PI):0.f));
    while(a>float(M_PI))a-=2.f*float(M_PI);
    while(a<-float(M_PI))a+=2.f*float(M_PI);
    return std::fabs(a)<=halfAngle;
}
/// The distance of a point from the segment a-b (2D).
static float segmentDistance(float px,float py,float ax,float ay,float bx,float by) {
    const float vx=bx-ax,vy=by-ay,l2=vx*vx+vy*vy;
    float t=l2>0.f?((px-ax)*vx+(py-ay)*vy)/l2:0.f;
    t=std::clamp(t,0.f,1.f);
    return icc::dist2d(px,py,ax+t*vx,ay+t*vy);
}
/// A character killed outright (a fall off the platform, Impaling Spear's kill): the spell's damage of its whole health.
static void killPlayer(LocalCreatureAI& ai,LocalRealmPlayer& p,uint32_t spell) {
    ai.g.soloUnscaledHit([&]{icc::carriedDamage(ai,p,spell,1,uint32_t(std::min<uint64_t>(uint64_t(p.health)+uint64_t(p.maxHealth)+1u,4000000000ull)));}); /* Solo-Balance: a share of health or an already scaled amount, never scaled again */
}
};

/// 4.1589 the characters an Ice Tomb or an Impaling Spear holds (npc_ice_tomb's DATA_TRAPPED_PLAYER, the spear's passenger).
std::unordered_map<uint64_t,uint64_t> icc3Holders; // holder creature guid -> held character
bool icc3Held(uint64_t player) {
    std::erase_if(icc3Holders,[&](const auto& e){const auto* s=npc(e.first);return !s||s->dead||s->npcUnsummoned||s->npcDespawned;});
    return std::any_of(icc3Holders.begin(),icc3Holders.end(),[&](const auto& e){return e.second==player;});
}

// ================================================================ Sister Svalna

// port 37126 boss_sister_svalna Northrend/IcecrownCitadel/icecrown_citadel.cpp
/// 4.1589 boss_sister_svalna (BossAI). Passive and immune at her perch until the gauntlet calls her; ACTION_START_GAUNTLET (4.1900
/// from Crok Scourgebane): the event in progress, her event line 25 s later. ACTION_KILL_CAPTAIN (Crok's points 1 and 2): Caress of
/// Death (70078, radius 500 at the captains, one target) - one random living Argent captain is killed (its Impaling Spear 70196's
/// SpellHitTarget: Unit::Kill). ACTION_RESURRECT_CAPTAINS (Crok's last point with the hall cleared): 7 s later her line and Revive
/// Champion (70053, spell_svalna_revive_champion): at most two random dead captains rise as their undead entries where they lie
/// (npcReviveAs) and she lands 5 yd ahead (MoveLand), which ends the event and makes her attackable. ACTION_RESET_EVENT (the
/// gauntlet's respawner): out of the event, her reset. At the pull (_JustEngagedWith) Crok's line and his attack on her, the aggro
/// line at 9 s (EVENT_SVALNA_COMBAT) and Impaling Spear at 15-20 s, then every 20-25 s: Aether Shield on herself and the spear on
/// a random character without one. Her death: Crok's reset (the event done), the living undead captains die, the surviving ones
/// say their line 6 s apart. Slay and death lines.
/// Deviations:
///  * Caress of Death and Revive Champion (refused) are carried as their script's outcome (the kill, the revival); Undeath is a
///    visual. She lands at her perch's x/y 5 yd ahead at the corridor floor (358.6) - 4.1652: Map::GetHeight below that height
///    where the host has the corridor loaded, else 358.6.
///  * Aether Shield 71463 (refused) is carried as immunity to every school for its 45 s; Hurl Spear 71466 (the spear's vehicle
///    spell that breaks it) cannot be used, so the shield always runs its course.
///  * Impaling Spear 71443 (refused) is carried: the Impaling Spear 38248 is summoned at the character and holds it (no seat - the
///    character is put back at the spear when it moves away) for as long as the spear lives; the character takes 10 % of its
///    maximum health as physical damage every second (71443's SPELL_AURA_PERIODIC_DAMAGE_PERCENT). Killing the spear frees it.
struct PortSisterSvalna : LocalBossAI {
    enum : uint8_t { kSayEventStart=0, kSayKillCaptain=1, kSayResurrectCaptains=2, kSayAggro=3, kSayKill=4, kSayCaptainDeath=5, kSayDeath=6,
                     kEmoteImpale=7, kEmoteBrokenShield=8 };
    enum : uint32_t { evStart=1, evLand=2, evCombat=3, evSpear=4, evShieldEnds=5, evResurrect=6 };
    enum : uint32_t { kPointLand=1 };
    static constexpr int32_t kActionKillCaptain=1,kActionStartGauntlet=2,kActionResurrectCaptains=3,kActionResetEvent=5;
    static constexpr uint32_t kCaptains[4]={37122,37123,37124,37125},kUndeadCaptains[4]={37491,37493,37494,37495},kCrok=37129;
    static constexpr float kLandZ=358.6f;
    bool eventInProgress=false,landed=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        if(engaged()||me().dead)return;
        sightAggro=landed;
        if(!landed){eventInProgress=false;setReactState(0);setUnitFlag(kLocalUnitFlagImmuneToPc,true);}
        else setReactState(1);
        applySchoolImmunity(127,false);
    }
    std::vector<LocalRealmNpc*> captains(bool alive) {
        std::vector<LocalRealmNpc*> out;
        for(const auto e:kCaptains)for(auto* c:creaturesWithEntryInRange(e,500.f))if(c->dead!=alive)out.push_back(c);
        if(alive)for(const auto e:kUndeadCaptains)for(auto* c:creaturesWithEntryInRange(e,500.f))if(!c->dead)out.push_back(c);
        return out;
    }
    void doAction(int32_t action) override {
        switch(action) {
            case kActionKillCaptain: { // CastCustomSpell(SPELL_CARESS_OF_DEATH, SPELLVALUE_MAX_TARGETS, 1): a living captain
                if(me().dead)break;
                std::vector<LocalRealmNpc*> list;
                for(const auto e:kCaptains)for(auto* c:creaturesWithEntryInRange(e,500.f))if(!c->dead)list.push_back(c);
                if(!list.empty())g.killNpcByNpc(*list[urand(0,uint32_t(list.size()-1))],me(),players());
                break;}
            case kActionStartGauntlet:
                if(landed||engaged())break;
                setUnitFlag(kLocalUnitFlagImmuneToPc,true);eventInProgress=true;events.schedule(evStart,25000);
                break;
            case kActionResurrectCaptains:events.reschedule(evResurrect,7000);break;
            case kActionResetEvent:eventInProgress=false;if(!engaged()&&!me().dead){events.reset();reset();}break;
            default:break;
        }
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        if(auto* c=findNearestCreature(kCrok,500.f,true)){talkBy(*c,5);attackStart(*c,me().guid);} // SAY_CROK_COMBAT_SVALNA
        events.schedule(evCombat,9000);events.schedule(evSpear,urand(15000,20000));
    }
    void justDied(uint64_t) override {
        _justDied();talk(kSayDeath);applySchoolImmunity(127,false);
        if(auto* c=findNearestCreature(kCrok,500.f,true))doActionOf(*c,kActionResetEvent);
        uint32_t delay=6000;
        for(auto* c:captains(true)) {
            const bool risen=std::find(std::begin(kUndeadCaptains),std::end(kUndeadCaptains),c->entry)!=std::end(kUndeadCaptains);
            if(risen)g.killNpcByNpc(*c,*c,players()); // Unit::Kill(crusader, crusader)
            else{survivors.push_back({c->guid,delay});delay+=6000;} // CaptainSurviveTalk
        }
    }
    struct Survivor { uint64_t guid; uint32_t ms; };
    std::vector<Survivor> survivors;
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSayKill);}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=kPointLand)return;
        landed=true;eventInProgress=false;sightAggro=true;
        setUnitFlag(kLocalUnitFlagImmuneToPc,false);setReactState(1);setHomeHere();
    }
    void impalingSpear() {
        auto picks=icc2::randomPlayers(*this,1,[&](const LocalRealmPlayer& p){return !g.icc3Held(p.guid);});
        if(picks.empty())return;
        auto* p=picks[0];
        applySchoolImmunity(127,true);events.reschedule(evShieldEnds,45000); // Aether Shield
        if(auto* s=summon(icc3::kImpalingSpear,p->x,p->y,p->z,p->orientation,kLocalSummonManual,0)) {
            g.icc3Holders[s->guid]=p->guid;
            talk(kEmoteImpale,p->guid);
        }
    }
    /// spell_svalna_revive_champion: two random dead captains (RemoveAliveTarget, RandomResize 2) rise; Land: MoveLand 5 yd ahead.
    void reviveChampion() {
        auto dead=captains(false);
        for(size_t i=dead.size();i>1;--i)std::swap(dead[i-1],dead[urand(0,uint32_t(i-1))]);
        if(dead.size()>2)dead.resize(2);
        for(auto* c:dead)for(size_t k=0;k<4;++k)if(c->entry==kCaptains[k]){reviveCreatureAs(*c,kUndeadCaptains[k]);break;}
        const float x=me().x+5.f*std::cos(me().orientation),y=me().y+5.f*std::sin(me().orientation);
        movePoint(kPointLand,x,y,g.groundZ(me().mapId,x,y,kLandZ)); // 4.1652 the corridor floor from Map::GetHeight where the host has it loaded
    }
    void updateAI(uint32_t diff) override {
        for(auto& sv:survivors) {
            if(!sv.ms)continue;
            sv.ms=sv.ms>diff?sv.ms-diff:0;
            if(!sv.ms)if(auto* c=creatureUnit(sv.guid);c&&!c->dead)talkBy(*c,4); // SAY_CAPTAIN_SURVIVE_TALK
        }
        std::erase_if(survivors,[](const Survivor& sv){return !sv.ms;});
        if(!landed&&!engaged()) {
            if(!eventInProgress)return;
            events.update(diff);
            switch(events.execute()) {
                case evStart:talk(kSayEventStart);break;
                case evResurrect:talk(kSayResurrectCaptains);reviveChampion();break;
                default:break;
            }
            return;
        }
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evCombat:setReactState(1);talk(kSayAggro);break;
                case evSpear:impalingSpear();events.repeat(urand(20000,25000));break;
                case evShieldEnds:applySchoolImmunity(127,false);break;
                case evResurrect:talk(kSayResurrectCaptains);reviveChampion();break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 37129 npc_crok_scourgebane Northrend/IcecrownCitadel/icecrown_citadel.cpp
/// 4.1900 npc_crok_scourgebane (npc_escortAI, script_waypoint 37129: five points down the Frostwing hall to Sister Svalna; no
/// despawn at the end or when far). Reset: defensive, Scourge Strike 71488 at 7.5-12.5 s (10-14 s) on his victim, Death Strike
/// 71489 at 25-30 s (5-10 s, only below 20 %). ACTION_START_GAUNTLET (at_icc_start_frostwing_gauntlet), unless the event is done
/// (Svalna DONE), running or he is dead: not attackable and immune, Svalna's and the four captains' ACTION_START_GAUNTLET, his
/// intro line, Arnath's at 7 s, his second at 14 s and at 37 s the path (attackable again). At each point's start the Ymirjar
/// within 150 yd whose home lies past the point's line (y 2600 / 2550 / 2515 / -, 2475) are its trash; points 1 and 2 have
/// Svalna kill a captain. At points 0 / 1 (their lines) and 2 he waits while trash lives; the trash dead (ACTION_VRYKUL_DEATH,
/// here each update) he goes on, and at point 4 his last line and Svalna's ACTION_RESURRECT_CAPTAINS (once). Below 10 % his
/// weakening line (Svalna's when she is his victim; once until healed above 25 %), no damage, Icebound Armor, then 3 % health
/// each second. Without a character within 60 yd (checked each second as he is hit) the damage is a hundredfold, and a lethal
/// one resets the gauntlet (FrostwingGauntletRespawner): the dead Ymirjar back, he, the captains and Svalna reset.
/// ACTION_RESET_EVENT: out of the event (done when Svalna is). Deviations: the Ymirjar deaths are seen by his own check, not
/// their SetGUID; the respawner leaves the living Ymirjar where they are and brings the dead back at once; Icebound Armor
/// (70714, refused) is not cast.
struct PortCrokScourgebane : LocalEscortAI {
    enum : uint8_t { kSayIntro1=0, kSayIntro3=1, kSayCombatWp0=2, kSayCombatWp1=3, kSayFinalWp=4, kSayWeakeningGauntlet=6, kSayWeakeningSvalna=7 };
    enum : uint32_t { evIntro2=1, evIntro3=2, evStartPathing=3, evScourgeStrike=4, evDeathStrike=5, evHealthCheck=6 };
    static constexpr uint32_t kScourgeStrike=71488,kDeathStrike=71489;
    static constexpr int32_t kActionKillCaptain=1,kActionStartGauntlet=2,kActionResurrectCaptains=3,kActionResetEvent=5;
    std::vector<uint64_t> aliveTrash;
    uint32_t currentWPid=0,wipeCheckMs=1000;
    bool active=false,handledWP4=false,eventDone=false,underTenText=false;
    using LocalEscortAI::LocalEscortAI;
    LocalRealmNpc* svalna(){return findNearestCreature(icc3::kSvalna,500.f);}
    void initializeAI() override {despawnAtEnd=false;despawnAtFar=false;eventDone=bossState(icc3::kBossSvalna)==kLocalBossDone;reset();}
    void reset() override {
        setReactState(1);underTenText=false;wipeCheckMs=1000;handledWP4=false;
        events.reset();events.schedule(evScourgeStrike,urand(7500,12500));events.schedule(evDeathStrike,urand(25000,30000));
    }
    void captainsDo(int32_t action) {
        for(const uint32_t e:{37122u,37123u,37124u,37125u})if(auto* c=findNearestCreature(e,500.f,true))doActionOf(*c,action);
    }
    void doAction(int32_t action) override {
        if(action==kActionStartGauntlet) {
            if(eventDone||active||me().dead)return;
            active=true;setUnitFlag(kLocalUnitFlagNonAttackable,true);setUnitFlag(kLocalUnitFlagImmuneToPc,true);
            if(auto* s=svalna())doActionOf(*s,kActionStartGauntlet);
            captainsDo(kActionStartGauntlet);
            talk(kSayIntro1);
            events.schedule(evIntro2,7000);events.schedule(evIntro3,14000);events.schedule(evStartPathing,37000);
        } else if(action==kActionResetEvent) {
            eventDone=bossState(icc3::kBossSvalna)==kLocalBossDone;
            active=false;aliveTrash.clear();currentWPid=0;handledWP4=false;
            if(!me().dead)enterEvadeModeOf(me());
        }
    }
    void finalPoint() {handledWP4=true;talk(kSayFinalWp);if(auto* s=svalna())doActionOf(*s,kActionResurrectCaptains);}
    void waypointReached(uint32_t id) override {
        switch(id) {
            case 0:talk(kSayCombatWp0);if(!aliveTrash.empty())setEscortPaused(true);break;
            case 1:talk(kSayCombatWp1);if(!aliveTrash.empty())setEscortPaused(true);break;
            case 2:if(!aliveTrash.empty())setEscortPaused(true);break;
            case 4:if(aliveTrash.empty()&&!handledWP4)finalPoint();break;
            default:break;
        }
    }
    void waypointStart(uint32_t id) override {
        currentWPid=id;
        float minY=0.f;
        switch(id) {
            case 0:minY=2600.f;break;
            case 1:minY=2550.f;if(auto* s=svalna())doActionOf(*s,kActionKillCaptain);break;
            case 2:minY=2515.f;if(auto* s=svalna())doActionOf(*s,kActionKillCaptain);break;
            case 4:minY=2475.f;break;
            default:break;
        }
        if(!minY)return;
        aliveTrash.clear(); // FrostwingVrykulSearcher within 150 yd, home past the line
        for(const auto e:icc3::kYmirjar)for(auto* m:creaturesWithEntryInRange(e,150.f))if(icc::alive(m)&&m->homeY>minY)aliveTrash.push_back(m->guid);
    }
    /// FrostwingGauntletRespawner: the Ymirjar back, Crok and the captains ACTION_RESET_EVENT, Svalna reset and evaded.
    void respawnGauntlet() {
        for(const auto e:icc3::kYmirjar)for(auto* m:creaturesWithEntryInRange(e,333.f))if(m->dead)m->respawnTimer=0.f;
        captainsDo(kActionResetEvent);
        if(auto* s=svalna();s&&!s->dead){doActionOf(*s,kActionResetEvent);enterEvadeModeOf(*s);}
        doAction(kActionResetEvent);
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(!wipeCheckMs) {
            wipeCheckMs=1000;
            bool near=false;
            for(auto* p:players())if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=60.f*60.f)near=true;
            if(!near) {
                damage=uint32_t(std::min<uint64_t>(uint64_t(damage)*100u,0xffffffffu));
                if(damage>=me().health){damage=0;respawnGauntlet();return;}
            }
        }
        if(healthBelowPctDamaged(10,damage)||me().health*10<=me().maxHealth) {
            if(!underTenText) {
                underTenText=true;
                const auto* v=creatureUnit(victim());
                talk(v&&v->entry==icc3::kSvalna?kSayWeakeningSvalna:kSayWeakeningGauntlet);
            }
            damage=0; // Icebound Armor 70714 (refused) is not cast: below 10 % no damage reaches him anyway
            events.reschedule(evHealthCheck,1000);
        }
    }
    void updateEscortAI(uint32_t diff) override {wipeCheckMs=wipeCheckMs>diff?wipeCheckMs-diff:0;(void)diff;}
    void updateAI(uint32_t diff) override {
        LocalEscortAI::updateAI(diff);
        if(!active)return;
        // ACTION_VRYKUL_DEATH: the trash dead goes from the list; empty, the path goes on (and point 4's call, once)
        if(!aliveTrash.empty()) {
            std::erase_if(aliveTrash,[&](uint64_t id){return !icc::alive(creatureUnit(id));});
            if(aliveTrash.empty()){setEscortPaused(false);if(currentWPid==4&&!handledWP4)finalPoint();}
        }
        updateVictim();
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evIntro2:if(auto* a=findNearestCreature(37122,500.f,true))talkBy(*a,5);break; // SAY_ARNATH_INTRO_2
            case evIntro3:talk(kSayIntro3);break;
            case evStartPathing:setUnitFlag(kLocalUnitFlagNonAttackable,false);setUnitFlag(kLocalUnitFlagImmuneToPc,false);start(true,0,0);break;
            case evScourgeStrike:doCastVictim(kScourgeStrike);events.schedule(evScourgeStrike,urand(10000,14000));break;
            case evDeathStrike:if(healthBelowPct(20))doCastVictim(kDeathStrike);events.schedule(evDeathStrike,urand(5000,10000));break;
            case evHealthCheck:
                if(me().health*4>me().maxHealth){underTenText=false;} // HealthAbovePct(25): Icebound Armor off
                else{me().health=std::min(me().maxHealth,me().health+me().maxHealth*3u/100u);events.schedule(evHealthCheck,1000);}
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 38248 npc_impaling_spear Northrend/IcecrownCitadel/icecrown_citadel.cpp
/// 4.1589 the Impaling Spear 38248 summoned by Sister Svalna's Impaling Spear (71443): it holds the character (the spear is a
/// vehicle in AzerothCore: VEHICLE_SPELL_RIDE_HARDCODED on the character) until it dies, the character dies, or Sister Svalna is
/// no longer in progress (it then despawns). Deviations: no seat - the character is put back at the spear when it is more than
/// 1 yd away; 71443's 10 % of maximum health per second is carried as physical damage; Hurl Spear is not offered.
struct PortImpalingSpear : LocalCreatureAI {
    enum : uint32_t { kSpearCarried=71443 };
    uint32_t tickMs=1000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);setCombatMovement(false);}
    uint64_t held() const {const auto it=g.icc3Holders.find(guid);return it==g.icc3Holders.end()?0:it->second;}
    void justDied(uint64_t) override {g.icc3Holders.erase(guid);despawnOrUnsummon(me());}
    void updateAI(uint32_t diff) override {
        auto& m=me();
        if(m.dead)return;
        auto* p=playerUnit(held());
        if(!p||p->dead||bossState(icc3::kBossSvalna)!=kLocalBossInProgress){g.icc3Holders.erase(guid);despawnOrUnsummon(m);return;}
        if(distance2(m.x,m.y,m.z,p->x,p->y,p->z)>1.f)g.uld5TeleportPlayer(*p,m.x,m.y,m.z,p->orientation);
        if(tickMs>diff){tickMs-=diff;return;}
        tickMs=1000;
        g.soloUnscaledHit([&]{icc::carriedDamage(*this,*p,kSpearCarried,1,std::max(1u,p->maxHealth/10u));}); /* Solo-Balance: a share of health or an already scaled amount, never scaled again */
    }
};

// ================================================================ Sindragosa

// port 36980 npc_ice_tomb Northrend/IcecrownCitadel/boss_sindragosa.cpp
/// 4.1589 npc_ice_tomb (NullCreatureAI). It holds the character it was summoned on (Ice Tomb 70157's stun); the character goes free
/// when the tomb dies, when the character dies, or when Sindragosa is no longer in progress. After 22.5 s in the tomb Asphyxiation
/// (71665: 8 % of maximum health per second) starts.
/// Deviations: no ice block object (GO_ICE_BLOCK) - the tomb creature is what Sindragosa's line-of-sight checks look for; the
/// character is held by being put back at the tomb (no stun aura, no untargetable aura) and Asphyxiation 71665 (refused) is carried
/// as physical damage.
struct PortIceTomb : LocalCreatureAI {
    enum : uint32_t { kAsphyxiationCarried=71665 };
    uint32_t asphyxiationMs=22500,tickMs=1000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);setCombatMovement(false);}
    uint64_t held() const {const auto it=g.icc3Holders.find(guid);return it==g.icc3Holders.end()?0:it->second;}
    void justDied(uint64_t) override {g.icc3Holders.erase(guid);despawnOrUnsummon(me());}
    void updateAI(uint32_t diff) override {
        auto& m=me();
        if(m.dead)return;
        auto* p=playerUnit(held());
        if(!p||p->dead||bossState(icc3::kBossSindragosa)!=kLocalBossInProgress){g.icc3Holders.erase(guid);despawnOrUnsummon(m);return;}
        if(distance2(m.x,m.y,m.z,p->x,p->y,p->z)>1.f)g.uld5TeleportPlayer(*p,m.x,m.y,m.z,p->orientation);
        if(asphyxiationMs){asphyxiationMs=asphyxiationMs>diff?asphyxiationMs-diff:0;return;}
        if(tickMs>diff){tickMs-=diff;return;}
        tickMs=1000;
        g.soloUnscaledHit([&]{icc::carriedDamage(*this,*p,kAsphyxiationCarried,1,std::max(1u,p->maxHealth*8u/100u));}); /* Solo-Balance: a share of health or an already scaled amount, never scaled again */
    }
};

// port 36853 boss_sindragosa Northrend/IcecrownCitadel/boss_sindragosa.cpp
/// 4.1589 boss_sindragosa (BossAI). Summoned when Rimefang and Spinestalker are dead: ACTION_START_FROSTWYRM - she flies in to her
/// landing point unattackable, lands and enters combat with the zone. The pull needs her requirements (CheckRequiredBosses, else she
/// evades). At the pull: Berserk at 10 min (raid emote, line, 26662), the air phase at 50 s (then every 110 s), and the land-phase
/// group - Cleave at 10 s (10-15 s), Tail Smash at 20 s (22-27 s), Frost Breath at 8-12 s (20-25 s), Unchained Magic at 9-14 s
/// (30-35 s, with its line) and Icy Grip at 33.5 s; Frost Aura and Permeating Chill on herself, the aggro line. Icy Grip pulls every
/// character to her and Blistering Cold follows 1 s later (its warning, a 5 s cast, the line 5 s later); in phase three Icy Grip
/// comes back at 65-70 s. The air phase: the line, she stops attacking and flies up 20 yd, to her air point, entombs RAID_MODE(2, 5, 2, 6) random
/// characters (Ice Tomb target count 2 in 10-man), flies to the far air point, drops four Frost Bombs 6 s apart from 7 s (each at a
/// random point of the platform at least 3 yd from an Ice Tomb, exploding 5.5 s after) and lands 5.5 s after the fourth, the land
/// group starting again (Cleave 13-15 s, Tail Smash 19-23 s, Frost Breath 7-10 s, Unchained Magic 12-17 s, Icy Grip 35-40 s).
/// Below 35 % (phase three, once she is on the ground): the air phase ends for good, the phase-two line, Mystic Buffet on herself, Ice
/// Tomb at 7-10 s (18-22 s) on a random character within 80 yd that is not her victim nor entombed (the frozen orb emote, Frost
/// Beacon; Icy Grip pushed back to at least 8 s). Slay, berserk and death lines; her evade sets FAIL.
/// Deviations:
///  * Flight is point moves (the air points carry the height); there is no hover or MoveTakeoff/MoveLand animation.
///  * Frost Aura 70084 (refused, an area aura) is carried: every 3 s every character within 80 yd takes 3000 frost.
///  * Permeating Chill 70109 (its proc on characters hitting her, 70107/70106) is not carried.
///  * Frost Breath 69649 / 73061 (refused) is carried: 27750-32250 frost at every character in her 90° front cone within 60 yd
///    after its cast; no attack-speed or movement slow.
///  * Tail Smash 71077 (refused) is carried: 11250-18750 physical at every character behind her (90°) within 20 yd; no knockback.
///  * 4.1900 Unchained Magic 69762 / Instability 69766 / Backlash 69770 are carried: at the event, besides her line, the mana users
///    (no hunters, no Protection / Retribution paladins, Enhancement shamans or Feral druids) split by their most-pointed tree
///    into healers and the rest, each list cut to GetSpawnMode() & 1 ? 3 : 1 (spell_sindragosa_unchained_magic), hold it 30 s;
///    each of their casts (playerSpellCast) adds an Instability stack (5 s, refreshed); its expiry deals Backlash, 2000 arcane per
///    stack, to the character (spell_sindragosa_instability_aura).
///  * Icy Grip 70117 / 70122 (spell_sindragosa_icy_grip, a jump to her) is carried as every character within 100 yd put next to her.
///    Blistering Cold 70123 (refused) is carried: after its 5 s cast every character within 25 yd takes 30000 frost.
///  * Frost Beacon 70126 and Ice Tomb 69712 / 69675 / 70157 (refused) are carried: 7 s after the beacon the character is entombed - the
///    Ice Tomb 36980 is summoned at it (npc_ice_tomb holds it) and the character and every character within 10 yd of it take Ice Tomb's
///    15600-16400 frost.
///  * Frost Bomb 69846 / 69845 (refused) is carried: 5.5 s after the drop every character takes 23563-26437 frost unless a living Ice
///    Tomb is within 3 yd of the line from the bomb to the character (the ice block's line-of-sight shelter). There is no bomb
///    creature or visual - the warning is the drop point itself (a summoned Frost Bomb 37186 would be inert here).
///  * Mystic Buffet 70128 / 70127 (refused) is carried: every 6 s every character not sheltered behind an Ice Tomb from her gains a
///    stack (8 s, refreshed); each stack is +10 % of the frost and shadow damage the ports above carry to that character.
///  * The weekly quest's weakening emote is not said (no weekly quest).
///  * 4.1900 the Shadowmourne step Frost Infusion (24757): a character wearing Shadow's Edge 49888 (its Unsated Craving 71168)
///    who damages her puts Shadow's Fate 71169 on her (spell_item_unsated_craving's proc; gone at her reset); each Frost Breath
///    on a 25-player character with the quest incomplete, the blade worn and no Frost-Imbued Blade adds a Frost Infusion 72292
///    stack (10 min), the hit at three stacks gives Frost-Imbued Blade 72290 (6 min) instead (spell_sindragosa_frost_breath);
///    at her death in 25 player with Shadow's Fate, Frost Infusion Quest Credit 72289 (QUEST_COMPLETE 24757, ReqTargetAura
///    Frost-Imbued Blade) completes the quest of the instance's characters holding the blade (the DBC area has no radius).
///  * 4.1900 Respite for a Tormented Soul (24872 / 24880): the Pulsing Life Crystal 50851's Life Infusion 72424 on her (its item
///    use reaches her SpellHit; refused once she holds Soul Preservation) lasts 30 s and every 2 s gives her a Life Infusion
///    72465 stack (10 s, refreshed by the next); each second 72465 checks the stacks (spell_sindragosa_soul_preservation_aura):
///    at Is25ManRaid() ? 75 : 30 she gets Soul Preservation 72466 (until her reset), 72424 ends and her loot mode is 3 (the
///    weekly quest's loot).
struct PortSindragosa : LocalBossAI {
    enum : uint8_t { kSayAggro=0, kSayUnchainedMagic=1, kEmoteWarnBlisteringCold=2, kSayBlisteringCold=3, kSayAirPhase=5, kSayPhase2=6,
                     kEmoteWarnFrozenOrb=7, kSayKill=8, kSayBerserk=9, kSayDeath=10, kEmoteBerserkRaid=11 };
    enum : uint32_t { evBerserk=1, evCleave=2, evTailSmash=3, evFrostBreath=4, evBreathDone=5, evUnchainedMagic=6, evIcyGrip=7,
                      evBlisteringCold=8, evBlisteringDone=9, evBlisteringYell=10, evAirPhase=11, evFrostBomb=12, evLand=13,
                      evThirdPhaseCheck=14, evIceTomb=15, evAirFar=16 };
    enum : uint32_t { kPointFlyIn=1, kPointLand=2, kPointAir=3, kPointAirFar=4, kPointLandGround=5 };
    static constexpr int32_t kActionStartFrostwyrm=-3685301;
    static constexpr uint8_t kGroupLand=1;
    static constexpr float kFlyIn[3]={4420.190f,2484.360f,232.5150f},kLandPos[3]={4419.190f,2484.570f,203.3848f},
                           kAirPos[3]={4475.990f,2484.430f,247.9340f},kAirFar[3]={4525.600f,2485.150f,245.0820f};
    struct Beacon { uint64_t player; uint32_t leftMs; };
    struct Bomb { float x,y,z; uint32_t leftMs; };
    std::vector<Beacon> beacons;
    std::vector<Bomb> bombs;
    std::unordered_map<uint64_t,std::pair<uint8_t,uint32_t>> buffet; // stacks, ms left
    uint32_t auraTickMs=3000,buffetTickMs=6000;
    uint8_t bombCount=0;
    bool isThirdPhase=false,inAir=false,landing=false,flyingIn=false,mysticBuffet=false;
    uint8_t mysticBuffetStack=0; // 4.1899 _mysticBuffetStack: the highest Mystic Buffet stack
    // Shadow's Fate on her, and the characters' Frost Infusion (stacks, expiry) and Frost-Imbued Blade (expiry), g.now
    bool shadowsFate=false;
    std::unordered_map<uint64_t,std::pair<uint8_t,double>> frostInfusion;
    std::unordered_map<uint64_t,double> frostBlade;
    static bool wearsShadowsEdge(const LocalRealmPlayer& p){return std::find(p.equipment.begin(),p.equipment.end(),49888u)!=p.equipment.end();}
    static bool frostInfusionQuest(const LocalRealmPlayer& p) {
        return std::any_of(p.quests.begin(),p.quests.end(),[](const auto& q){return q.id==24757u&&q.status==LocalQuestStatus::Active;});
    }
    bool holdsBlade(uint64_t p) const {const auto it=frostBlade.find(p);return it!=frostBlade.end()&&it->second>g.now;}
    // Life Infusion (72424 ms left, its 2 s tick), the 72465 stacks and their 10 s, Soul Preservation (72466)
    uint32_t lifeInfusionMs=0,lifeInfusionTickMs=2000,lifeStacks=0,lifeStacksMs=0,lifeCheckMs=1000;
    bool soulPreservation=false;
    void spellHit(uint64_t,uint32_t spell) override {
        if(spell!=72424u||soulPreservation||me().dead)return; // ExcludeTargetAuraSpell 72466
        lifeInfusionMs=30000;lifeInfusionTickMs=2000;
    }
    uint32_t lootMode() override {return soulPreservation?3u:1u;} // SetLootMode(3)
    void lifeInfusionTick(uint32_t diff) {
        if(lifeInfusionMs) { // 72424's periodic trigger of 72465 every 2 s
            lifeInfusionMs=lifeInfusionMs>diff?lifeInfusionMs-diff:0;
            if(lifeInfusionTickMs>diff)lifeInfusionTickMs-=diff;
            else{lifeInfusionTickMs+=2000-diff;++lifeStacks;lifeStacksMs=10000;}
        }
        if(!lifeStacks)return;
        if(lifeStacksMs>diff)lifeStacksMs-=diff;else{lifeStacks=0;lifeStacksMs=0;return;}
        if(lifeCheckMs>diff){lifeCheckMs-=diff;return;}
        lifeCheckMs+=1000-diff;
        if(lifeStacks>=(is25ManRaid()?75u:30u)) { // spell_sindragosa_soul_preservation_aura::PeriodicTick
            soulPreservation=true;lifeInfusionMs=0;lifeStacks=0;lifeStacksMs=0;
        }
    }
    /// spell_sindragosa_frost_breath::HandleInfusion on a character the breath hit.
    void frostInfusionHit(const LocalRealmPlayer& p) {
        if(!(spawnMode()&1u)||!frostInfusionQuest(p))return; // GetRaidDifficulty() & RAID_DIFFICULTY_MASK_25MAN, QUEST_STATUS_INCOMPLETE
        if(!wearsShadowsEdge(p)||holdsBlade(p.guid))return;
        auto it=frostInfusion.find(p.guid);
        if(it!=frostInfusion.end()&&it->second.second>g.now&&it->second.first>=3){frostInfusion.erase(it);frostBlade[p.guid]=g.now+360.0;return;}
        auto& in=frostInfusion[p.guid];
        in.first=in.second>g.now?uint8_t(std::min<int>(in.first+1,255)):1;in.second=g.now+600.0;
    }
    // Unchained Magic holders (ms left) and their Instability (stacks, ms left)
    std::unordered_map<uint64_t,uint32_t> unchained;
    std::unordered_map<uint64_t,std::pair<uint8_t,uint32_t>> instability;
    /// Player::GetMostPointsTalentTree: the class's tree (TalentTab order 0..2) with the most points, the first on a tie.
    int mostPointsTree(const LocalRealmPlayer& p) {
        static constexpr std::pair<uint32_t,int> kOrder[]={{81,0},{41,1},{61,2},{161,0},{164,1},{163,2},{182,0},{181,1},{183,2},{201,0},{202,1},{203,2},
            {261,0},{263,1},{262,2},{283,0},{281,1},{282,2},{302,0},{303,1},{301,2},{361,0},{363,1},{362,2},{382,0},{383,1},{381,2},{398,0},{399,1},{400,2}};
        uint32_t points[3]={0,0,0};
        for(auto [id,rank]:p.talents)if(const auto* s=localTalentSpell(*g.content,id,rank))
            for(const auto& [tab,order]:kOrder)if(tab==s->talentTab){points[order]+=rank;break;}
        int best=0;for(int i=1;i<3;++i)if(points[i]>points[best])best=i;
        return best;
    }
    /// UnchainedMagicTargetSelector(removeHealers): true drops the character from that list.
    bool unchainedDrop(const LocalRealmPlayer& p,bool removeHealers) {
        if(p.classId==1||p.classId==4||p.classId==6||p.classId==3)return true; // not POWER_MANA / CLASS_HUNTER
        const int t=mostPointsTree(p);
        if((p.classId==2&&t>=1)||(p.classId==7&&t==1)||(p.classId==11&&t==1))return true;
        const bool healer=(p.classId==11&&t==2)||(p.classId==2&&t==0)||(p.classId==5&&t<=1)||(p.classId==7&&t==2);
        return removeHealers==healer;
    }
    void unchainedMagic() {
        std::vector<LocalRealmPlayer*> heal,dps;
        for(auto* p:icc::instancePlayers(*this))if(!p->dead){if(!unchainedDrop(*p,false))heal.push_back(p);if(!unchainedDrop(*p,true))dps.push_back(p);}
        const size_t maxSize=(spawnMode()&1u)?3:1; // GetSpawnMode() & 1 ? 3 : 1
        for(auto* list:{&heal,&dps}) {
            for(size_t i=list->size();i>1;--i)std::swap((*list)[i-1],(*list)[urand(0,uint32_t(i-1))]);
            if(list->size()>maxSize)list->resize(maxSize);
            for(auto* p:*list)unchained[p->guid]=30000;
        }
    }
    void playerSpellCast(uint64_t player,uint32_t spell) override {
        if(spell==69770u||spell==69766u)return;
        const auto it=unchained.find(player);
        if(it==unchained.end()||!it->second)return;
        auto& in=instability[player];in.first=uint8_t(std::min<int>(in.second?in.first+1:1,255));in.second=5000; // SPELL_INSTABILITY
    }
    void unchainedTick(uint32_t diff) {
        for(auto& [id,ms]:unchained)ms=ms>diff?ms-diff:0;
        std::erase_if(unchained,[](const auto& e){return !e.second;});
        for(auto& [id,v]:instability) {
            if(!v.second)continue;
            if(v.second>diff){v.second-=diff;continue;}
            v.second=0;
            if(auto* p=playerUnit(id);p&&!p->dead)g.npcAuraDamage(me(),*p,69770,64,2000u*v.first,players(),false); // Backlash: the aura's amount
        }
        std::erase_if(instability,[](const auto& e){return !e.second.second;});
    }
    using LocalBossAI::LocalBossAI;
    uint32_t getData(uint32_t type) override {return type==0?mysticBuffetStack:0u;} // DATA_MYSTIC_BUFFET_STACK
    void reset() override {
        LocalBossAI::reset();
        if(engaged()||me().dead)return;
        isThirdPhase=inAir=mysticBuffet=false;bombCount=0;beacons.clear();bombs.clear();buffet.clear();unchained.clear();instability.clear();
        shadowsFate=false; // the evade's RemoveAllAuras
        soulPreservation=false;lifeInfusionMs=0;lifeStacks=0;lifeStacksMs=0;
        if(!flyingIn){setReactState(2);holdChase(false);}
    }
    uint32_t buffeted(uint64_t p,uint32_t raw) {
        const auto it=buffet.find(p);
        if(it==buffet.end()||!it->second.second)return raw;
        return raw+raw*it->second.first/10u;
    }
    void magicDamage(LocalRealmPlayer& p,uint32_t spell,uint32_t school,uint32_t lo,uint32_t hi){icc::carriedDamage(*this,p,spell,school,buffeted(p.guid,urand(lo,hi)));}
    std::vector<LocalRealmNpc*> tombs(){std::vector<LocalRealmNpc*> t;for(auto* m:creaturesWithEntry(icc3::kIceTomb))if(icc::alive(m))t.push_back(m);return t;}
    bool sheltered(float fx,float fy,const LocalRealmPlayer& p,const std::vector<LocalRealmNpc*>& t) {
        for(auto* m:t)if(icc3::segmentDistance(m->x,m->y,fx,fy,p.x,p.y)<3.f&&icc::dist2d(m->x,m->y,p.x,p.y)>0.5f)return true;
        return false;
    }
    void releaseTombs() {
        for(auto* m:creaturesWithEntry(icc3::kIceTomb)){g.icc3Holders.erase(m->guid);despawnOrUnsummon(*m);}
        beacons.clear();
    }
    void doAction(int32_t action) override {
        if(action!=kActionStartFrostwyrm||landing)return;
        landing=true;
        if(me().dead)return;
        flyingIn=true;
        setUnitFlag(kLocalUnitFlagNonAttackable,true);setReactState(0);
        movePoint(kPointFlyIn,kFlyIn[0],kFlyIn[1],kFlyIn[2]);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        switch(id) {
            case kPointFlyIn:movePoint(kPointLand,kLandPos[0],kLandPos[1],kLandPos[2]);break;
            case kPointLand:
                flyingIn=false;
                setUnitFlag(kLocalUnitFlagNonAttackable,false);setReactState(2);
                me().homeX=kLandPos[0];me().homeY=kLandPos[1];me().homeZ=kLandPos[2];
                setInCombatWithZone(); // Sindragosa enters combat as soon as she lands
                break;
            case kPointAir:
                for(auto* p:icc2::randomPlayers(*this,raidMode<uint32_t>(2,5,2,6),[&](const LocalRealmPlayer& c){return !g.icc3Held(c.guid);}))beacons.push_back({p->guid,7000}); // 4.1877 SPELLVALUE_MAX_TARGETS RAID_MODE(2, 5, 2, 6)
                setFacing(float(M_PI));
                movePoint(kPointAirFar,kAirFar[0],kAirFar[1],kAirFar[2]);
                events.schedule(evFrostBomb,7000);bombCount=0;
                break;
            case kPointAirFar:setFacing(float(M_PI));break;
            case kPointLandGround:
                inAir=false;setReactState(2);holdChase(false);
                break;
            default:break;
        }
    }
    void justEngagedWith(uint64_t) override {
        if(!icc3::sindragosaReady(*this)){enterEvadeModeOf(me());return;}
        isThirdPhase=false;bombCount=0;mysticBuffet=false;buffet.clear();mysticBuffetStack=0;
        events.reset();
        events.schedule(evBerserk,600000);events.schedule(evAirPhase,50000);
        events.schedule(evCleave,10000,kGroupLand);events.schedule(evTailSmash,20000,kGroupLand);
        events.schedule(evFrostBreath,urand(8000,12000),kGroupLand);events.schedule(evUnchainedMagic,urand(9000,14000),kGroupLand);
        events.schedule(evIcyGrip,33500,kGroupLand);
        auraTickMs=3000;
        _justEngagedWith();
        talk(kSayAggro);
    }
    void enterEvadeMode() override {setBossState(icc3::kBossSindragosa,kLocalBossFail);releaseTombs();LocalBossAI::enterEvadeMode();}
    void justDied(uint64_t) override {
        _justDied();talk(kSayDeath);
        if(is25ManRaid()&&shadowsFate) // DoCastAOE(SPELL_FROST_INFUSION_CREDIT)
            for(auto* p:icc::instancePlayers(*this))if(holdsBlade(p->guid)&&localQuestIncomplete(*p,24757))
                g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|24757u,0,1});
        releaseTombs();
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSayKill);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(const auto* a=playerUnit(attacker);a&&damage&&wearsShadowsEdge(*a))shadowsFate=true; // Unsated Craving's Shadow's Fate
        LocalBossAI::damageTaken(attacker,damage);
        if(!damage||isThirdPhase)return;
        if(healthBelowPctDamaged(35,damage)){isThirdPhase=true;events.cancel(evAirPhase);events.schedule(evThirdPhaseCheck,1000);}
    }
    void entomb(LocalRealmPlayer& p) {
        if(auto* t=summon(icc3::kIceTomb,p.x,p.y,p.z,p.orientation,kLocalSummonManual,0))g.icc3Holders[t->guid]=p.guid;
        for(auto* c:icc::instancePlayers(*this))
            if(icc::dist2d(c->x,c->y,p.x,p.y)<=10.f)magicDamage(*c,70157,16,15600,16400);
    }
    void timers(uint32_t diff) {
        auto& m=me();
        unchainedTick(diff); // 4.1900
        lifeInfusionTick(diff); // 4.1900
        if(auraTickMs>diff)auraTickMs-=diff;
        else {
            auraTickMs=3000;
            for(auto* p:icc::instancePlayers(*this))if(distance2(p->x,p->y,p->z,m.x,m.y,m.z)<=6400.f)magicDamage(*p,70084,16,3000,3000);
        }
        for(auto& [id,v]:buffet)v.second=v.second>diff?v.second-diff:0;
        if(mysticBuffet) {
            if(buffetTickMs>diff)buffetTickMs-=diff;
            else {
                buffetTickMs=6000;
                const auto t=tombs();
                for(auto* p:icc::instancePlayers(*this)) {
                    if(sheltered(m.x,m.y,*p,t))continue;
                    auto& b=buffet[p->guid];
                    b.first=uint8_t(b.second?std::min<int>(b.first+1,255):1);b.second=8000;
                    mysticBuffetStack=std::max(mysticBuffetStack,b.first);
                }
            }
        }
        for(auto& b:beacons) {
            b.leftMs=b.leftMs>diff?b.leftMs-diff:0;
            if(!b.leftMs)if(auto* p=playerUnit(b.player);p&&!p->dead)entomb(*p);
        }
        std::erase_if(beacons,[](const Beacon& b){return !b.leftMs;});
        for(auto& b:bombs) {
            b.leftMs=b.leftMs>diff?b.leftMs-diff:0;
            if(b.leftMs)continue;
            const auto t=tombs();
            for(auto* p:icc::instancePlayers(*this))if(!sheltered(b.x,b.y,*p,t))magicDamage(*p,69845,16,23563,26437);
        }
        std::erase_if(bombs,[](const Bomb& b){return !b.leftMs;});
    }
    void dropFrostBomb() {
        const auto t=tombs();
        float x=0,y=0;
        for(int tries=10;tries>0;--tries) {
            x=float(urand(0,7500))/100.f+4350.f;y=float(urand(0,7500))/100.f+2450.f;
            if(std::none_of(t.begin(),t.end(),[&](const LocalRealmNpc* m){return icc::dist2d(m->x,m->y,x,y)<3.f;}))break;
        }
        bombs.push_back({x,y,g.groundZOr(me().mapId,x,y,205.f,kLandPos[2]),5500}); // 4.1659 destZ 205 then UpdateGroundPositionZ
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        timers(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            auto& m=me();
            switch(id) {
                case evBerserk:talk(kEmoteBerserkRaid);talk(kSayBerserk);doCastSelf(icc3::kBerserk,true);break;
                case evCleave:doCastVictim(19983);events.schedule(evCleave,urand(10000,15000),kGroupLand);break;
                case evTailSmash:
                    for(auto* p:icc::instancePlayers(*this))if(icc3::inCone(m,p->x,p->y,20.f,float(M_PI)/4.f,true))icc::carriedDamage(*this,*p,71077,1,11250,18750);
                    events.schedule(evTailSmash,urand(22000,27000),kGroupLand);
                    break;
                case evFrostBreath:
                    holdChase(true);events.schedule(evBreathDone,1500); // its cast
                    events.schedule(evFrostBreath,urand(20000,25000),kGroupLand);
                    break;
                case evBreathDone:
                    holdChase(false);
                    for(auto* p:icc::instancePlayers(*this))if(icc3::inCone(m,p->x,p->y,60.f,float(M_PI)/4.f)) {
                        magicDamage(*p,isThirdPhase?73061:69649,16,27750,32250);
                        if(!p->dead)frostInfusionHit(*p); // 4.1900 AfterHit
                    }
                    break;
                case evUnchainedMagic:talk(kSayUnchainedMagic);unchainedMagic();events.schedule(evUnchainedMagic,urand(30000,35000),kGroupLand);break;
                case evIcyGrip:
                    for(auto* p:icc::instancePlayers(*this)) {
                        if(distance2(p->x,p->y,p->z,m.x,m.y,m.z)>10000.f||g.icc3Held(p->guid))continue;
                        const float a=float(urand(0,628))/100.f;
                        g.uld5TeleportPlayer(*p,m.x+2.f*std::cos(a),m.y+2.f*std::sin(a),m.z,a+float(M_PI));
                    }
                    events.delayEventsToMax(1001,0);
                    events.schedule(evBlisteringCold,1000,kGroupLand);
                    if(events.timeUntil(evIceTomb)<7000)events.reschedule(evIceTomb,7000);
                    break;
                case evBlisteringCold:
                    talk(kEmoteWarnBlisteringCold);holdChase(true);
                    events.schedule(evBlisteringDone,5000);events.schedule(evBlisteringYell,5000,kGroupLand);
                    if(isThirdPhase)events.reschedule(evIcyGrip,urand(65000,70000));
                    break;
                case evBlisteringDone:
                    holdChase(false);
                    for(auto* p:icc::instancePlayers(*this))if(distance2(p->x,p->y,p->z,m.x,m.y,m.z)<=625.f)magicDamage(*p,70123,16,30000,30000);
                    break;
                case evBlisteringYell:talk(kSayBlisteringCold);break;
                case evAirPhase:
                    inAir=true;talk(kSayAirPhase);setReactState(0);holdChase(true);
                    events.cancel(evBreathDone);events.cancel(evBlisteringDone);
                    events.cancelGroup(kGroupLand);events.schedule(evAirPhase,110000);
                    movePoint(kPointAir,kAirPos[0],kAirPos[1],kAirPos[2]);
                    break;
                case evFrostBomb:
                    ++bombCount;dropFrostBomb();
                    if(bombCount>=4)events.schedule(evLand,5500);
                    else events.schedule(evFrostBomb,6000);
                    break;
                case evLand:
                    events.schedule(evCleave,urand(13000,15000),kGroupLand);events.schedule(evTailSmash,urand(19000,23000),kGroupLand);
                    events.schedule(evFrostBreath,urand(7000,10000),kGroupLand);events.schedule(evUnchainedMagic,urand(12000,17000),kGroupLand);
                    events.schedule(evIcyGrip,urand(35000,40000),kGroupLand);
                    movePoint(kPointLandGround,kLandPos[0],kLandPos[1],kLandPos[2]);
                    break;
                case evThirdPhaseCheck:
                    if(!inAir) {
                        talk(kSayPhase2);
                        events.schedule(evIceTomb,urand(7000,10000));
                        events.reschedule(evIcyGrip,urand(35000,40000),kGroupLand);
                        mysticBuffet=true;buffetTickMs=6000;
                    } else events.schedule(evThirdPhaseCheck,5000);
                    break;
                case evIceTomb: {
                    auto picks=icc2::randomPlayers(*this,1,[&](const LocalRealmPlayer& p){
                        return p.guid!=victim()&&!g.icc3Held(p.guid)&&distance2(p.x,p.y,p.z,m.x,m.y,m.z)<=6400.f&&
                               std::none_of(beacons.begin(),beacons.end(),[&](const Beacon& b){return b.player==p.guid;});});
                    if(!picks.empty()) {
                        talk(kEmoteWarnFrozenOrb,picks[0]->guid);
                        beacons.push_back({picks[0]->guid,7000});
                        if(events.timeUntil(evIcyGrip)<8000)events.reschedule(evIcyGrip,8000,kGroupLand);
                    }
                    events.schedule(evIceTomb,urand(18000,22000));
                    break;
                }
                default:break;
            }
            if(casting())return;
        }
        if(inAir||events.has(evBreathDone)||events.has(evBlisteringDone))return;
        doMeleeAttackIfReady();
    }
};

/// 4.1589 instance_icecrown_citadel's OnUnitDeath of Rimefang and Spinestalker: Sindragosa summoned and flown in once both are dead
/// (her spawn point, ACTION_START_FROSTWYRM), unless she is DONE or already there.
void icc3FrostwyrmDied(LocalCreatureAI& ai) {
    if(ai.bossState(icc3::kBossSindragosa)==kLocalBossDone)return;
    for(const uint32_t e:{icc3::kRimefang,icc3::kSpinestalker})for(auto* m:ai.creaturesWithEntry(e))if(icc::alive(m))return;
    for(auto* m:ai.creaturesWithEntry(icc3::kSindragosa))if(icc::alive(m))return;
    if(auto* s=ai.summon(icc3::kSindragosa,4818.6997f,2483.7102f,287.06497f,3.286661f,kLocalSummonDead,0))ai.doActionOf(*s,PortSindragosa::kActionStartFrostwyrm);
}

/// 4.1589 the common part of npc_spinestalker and npc_rimefang_icc (ScriptedAI): defensive, hovering at its spawn until its side's
/// trash is dead; then (ACTION_START_FROSTWYRM) it flies to its fly point and lands at its landing point, immune to characters until
/// it has landed. Its death tells the instance (icc3FrostwyrmDied).
/// Deviation: the trash is found by position (see the header); immunity to characters while hovering (AzerothCore keeps it out
/// of reach by its height alone - the local realm has no flying creatures out of melee reach).
struct PortFrostwyrmBase : LocalCreatureAI {
    enum : uint32_t { kPointFlyIn=1, kPointLand=2 };
    bool summoned=false,landed=false;
    uint32_t checkMs=2000;
    using LocalCreatureAI::LocalCreatureAI;
    virtual bool northSide() const=0;
    virtual const float* flyPos() const=0;
    virtual const float* landPos() const=0;
    void reset() override {
        events.reset();setReactState(1);
        if(!landed){setUnitFlag(kLocalUnitFlagImmuneToPc,true);sightAggro=false;}
    }
    bool trashDead() {
        for(const uint32_t e:{icc3::kFrostwardenHandler,icc3::kFrostwingWhelp})
            for(auto* m:creaturesWithEntryInRange(e,250.f))
                if(icc::alive(m)&&((m->y>2484.f)==northSide()))return false;
        return true;
    }
    void justDied(uint64_t) override {events.reset();g.icc3FrostwyrmDied(*this);}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        if(id==kPointFlyIn)movePoint(kPointLand,landPos()[0],landPos()[1],landPos()[2]);
        else if(id==kPointLand) {
            landed=true;sightAggro=true;setUnitFlag(kLocalUnitFlagImmuneToPc,false);
            me().homeX=landPos()[0];me().homeY=landPos()[1];me().homeZ=landPos()[2];setFacing(landPos()[3]);
        }
    }
    /// Out of combat: the fly-in once its trash is dead. True while it handled the tick.
    bool flyInCheck(uint32_t diff) {
        if(summoned||engaged())return false;
        if(checkMs>diff){checkMs-=diff;return true;}
        checkMs=2000;
        if(trashDead()){summoned=true;movePoint(kPointFlyIn,flyPos()[0],flyPos()[1],flyPos()[2]);}
        return true;
    }
};

// port 37534 npc_spinestalker Northrend/IcecrownCitadel/boss_sindragosa.cpp
/// 4.1589 npc_spinestalker: Bellowing Roar at 20-25 s (25-30 s), Cleave at 10-15 s (10-15 s), Tail Sweep at 8-12 s (22-25 s).
struct PortSpinestalker : PortFrostwyrmBase {
    enum : uint32_t { evRoar=1, evCleave=2, evTailSweep=3 };
    static constexpr float kFly[4]={4418.895f,2514.233f,230.4864f,3.396045f},kLand[4]={4418.895f,2514.233f,203.3848f,3.396045f};
    using PortFrostwyrmBase::PortFrostwyrmBase;
    bool northSide() const override {return true;}
    const float* flyPos() const override {return kFly;}
    const float* landPos() const override {return kLand;}
    void reset() override {
        PortFrostwyrmBase::reset();
        events.schedule(evRoar,urand(20000,25000));events.schedule(evCleave,urand(10000,15000));events.schedule(evTailSweep,urand(8000,12000));
    }
    void updateAI(uint32_t diff) override {
        if(flyInCheck(diff))return;
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evRoar:doCastSelf(36922);events.repeat(urand(25000,30000));break;
            case evCleave:doCastVictim(40505);events.repeat(urand(10000,15000));break;
            case evTailSweep:doCastVictim(71370);events.repeat(urand(22000,25000));break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 37533 npc_rimefang_icc Northrend/IcecrownCitadel/boss_sindragosa.cpp
/// 4.1589 npc_rimefang (npc_rimefang_icc): Frost Aura at the pull, Frost Breath at 12-15 s (20-25 s; 5 s later while flying), Icy
/// Blast at 30-35 s: it stops attacking, rises 25 yd, and casts Icy Blast at a random character every 3 s, RAID_MODE(5, 7, 6, 8) - 1 times (4.1877; was
/// the 10-man count only), then lands and attacks again; the next Icy Blast 60-70 s after the rise.
/// Deviations:
///  * Frost Aura 71387 (refused, an area aura) is carried: every 2 s every character within 100 yd takes 1200 frost.
///  * Frost Breath 71386 (refused) is carried: 17000-23000 frost at every character in its 90° front cone within 100 yd.
///  * Icy Blast 71376 (refused) is carried: Icy Blast 71377's 4813-6187 frost at the character and within 7 yd of it, and the Icy
///    Blast area 71380 left there for 60 s - 5550-6450 frost every 2 s within 7 yd (no slow).
///  * The rise and landing are point moves 25 yd straight up and down (no map height lookup).
struct PortRimefang : PortFrostwyrmBase {
    enum : uint32_t { evFrostBreath=1, evIcyBlast=2, evIcyBlastCast=3 };
    enum : uint32_t { kPointRise=3, kPointLandGround=4 };
    static constexpr float kFly[4]={4413.309f,2456.421f,233.3795f,2.890186f},kLand[4]={4413.309f,2456.421f,203.3848f,2.890186f};
    uint8_t icyBlastCounter=0;
    bool flying=false;
    uint32_t auraMs=2000;
    std::vector<LocalIccPatch> patches;
    using PortFrostwyrmBase::PortFrostwyrmBase;
    bool northSide() const override {return false;}
    const float* flyPos() const override {return kFly;}
    const float* landPos() const override {return kLand;}
    void reset() override {
        PortFrostwyrmBase::reset();
        events.schedule(evFrostBreath,urand(12000,15000));events.schedule(evIcyBlast,urand(30000,35000));
        icyBlastCounter=0;flying=false;patches.clear();
    }
    void justEngagedWith(uint64_t) override {auraMs=2000;}
    void movementInform(uint32_t type,uint32_t id) override {
        PortFrostwyrmBase::movementInform(type,id);
        if(type!=kLocalMotionPoint)return;
        if(id==kPointRise)events.schedule(evIcyBlastCast,250);
        else if(id==kPointLandGround){flying=false;setReactState(1);holdChase(false);}
    }
    void updateAI(uint32_t diff) override {
        if(flyInCheck(diff))return;
        if(!updateVictim())return;
        events.update(diff);
        auto& m=me();
        if(auraMs>diff)auraMs-=diff;
        else {auraMs=2000;for(auto* p:icc::instancePlayers(*this))if(distance2(p->x,p->y,p->z,m.x,m.y,m.z)<=10000.f)icc::carriedDamage(*this,*p,71387,16,1200);}
        localIccPatchesUpdate(*this,patches,diff);
        if(casting())return;
        switch(events.execute()) {
            case evFrostBreath:
                if(!flying) {
                    for(auto* p:icc::instancePlayers(*this))if(icc3::inCone(m,p->x,p->y,100.f,float(M_PI)/4.f))icc::carriedDamage(*this,*p,71386,16,17000,23000);
                    events.repeat(urand(20000,25000));
                } else events.repeat(5000);
                break;
            case evIcyBlast:
                icyBlastCounter=raidMode<uint8_t>(5,7,6,8);flying=true; /* 4.1877 _icyBlastCounter = RAID_MODE<uint8>(5, 7, 6, 8) */setReactState(0);holdChase(true);
                movePoint(kPointRise,m.x,m.y,m.z+25.f);
                events.repeat(urand(60000,70000)+2000);
                break;
            case evIcyBlastCast:
                if(--icyBlastCounter) {
                    auto picks=icc2::randomPlayers(*this,1,[](const LocalRealmPlayer&){return true;});
                    if(!picks.empty()) {
                        auto* t=picks[0];
                        setFacing(angleTo(t->guid));
                        icc2::damageAround(*this,t->x,t->y,t->z,7.f,71377,16,4813,6187);
                        patches.push_back({t->x,t->y,t->z,7.f,60000,2000,2000,71380,16,5550,6450});
                    }
                    events.schedule(evIcyBlastCast,3000);
                } else movePoint(kPointLandGround,m.x,m.y,m.z-25.f);
                break;
            default:break;
        }
        if(flying)return;
        doMeleeAttackIfReady();
    }
};

// ================================================================ The Lich King

/// 4.1589 the Lich King's positions (boss_the_lich_king.cpp).
struct icc3lk {
static constexpr float kCenter[3]={503.6282f,-2124.655f,840.8569f},kTirionSpawn[4]={505.2118f,-2124.353f,840.9403f,3.141593f},
                       kTirionIntro[3]={488.2970f,-2124.840f,840.8569f},kTirionCharge[3]={472.8500f,-2124.350f,840.8570f},
                       kLichKingIntro[3][3]={{432.0851f,-2123.673f,864.6582f},{457.8351f,-2123.423f,841.1582f},{465.0730f,-2123.470f,840.8569f}};
static constexpr float kPlatformZ=840.86f;
/// IsValidPlatformTarget: on the platform (within 90 yd of the centre, between 840 and 875 high).
static bool onPlatform(const LocalRealmPlayer& p){return icc::dist2d(p.x,p.y,kCenter[0],kCenter[1])<90.f&&p.z>840.f&&p.z<875.f;}
};

// port 38995 npc_tirion_fordring_tft Northrend/IcecrownCitadel/boss_the_lich_king.cpp
/// 4.1589 npc_tirion_fordring_tft (ScriptedAI). His gossip (menu 10993) while the Lich King is not started: he walks to his intro
/// point and starts the intro - the Lich King's first line at once, the Lich King's walk down at 3 s, his first line at 14 s, the
/// Lich King's second line at 23 s, his second line at 48 s, his charge at 53 s, the Lich King's Ice Lock and third line at 54 s and
/// the pull at 55 s (EVENT_INTRO_FINISH: the Lich King attackable, aggressive, in combat with the zone). ACTION_OUTRO (the Lich King
/// at 10 %): his outro lines (2 at 70 s, 3 at 95 s); his last line when the Lich King falls below 500000 health.
/// Deviations: Ice Lock 71614 (refused) is carried as Tirion stunned (UNIT_FLAG_STUNNED) until the outro; the emote spells
/// (73213, 73330) and the Light's Blessing / Frostmourne break sequence of the outro are not cast (see PortTheLichKing).
struct PortTirionFordringTft : LocalCreatureAI {
    enum : uint8_t { kSayIntro1=0, kSayIntro2=1, kSayOutro1=2, kSayOutro2=3, kSayOutro3=4 };
    enum : uint32_t { evTalk1=1, evTalk2=2, evCharge=3, evOutro1=4, evOutro2=5 };
    static constexpr int32_t kActionStartIntro=-3899501,kActionOutro=-3899502,kActionOutroLast=-3899503;
    using LocalCreatureAI::LocalCreatureAI;
    /// 4.1895 DATA_LK_HC_AVAILABLE: false once Putricide, Lana'thel or Sindragosa fell on normal in this instance - which the
    /// realm cannot do (an instance keeps the difficulty it was made with), so it is always true here.
    bool lichKingHeroicAvailable() const {return true;}
    bool gossipOff(){return bossState(icc3::kBossLichKing)==kLocalBossDone||(isHeroic()&&!lichKingHeroicAvailable());}
    void reset() override {events.reset();setReactState(0);setNpcFlags(gossipOff()?0u:1u);sightAggro=false;} // 4.1895 IsHeroic() && !LK_HC
    void justReachedHome() override {if(!gossipOff())setNpcFlags(1);} // 4.1895 JustReachedHome: the gossip back unless done / heroic unavailable
    LocalRealmNpc* lichKing(){return icc2::first(*this,icc3::kLichKing);}
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return true;
        const uint8_t st=bossState(icc3::kBossLichKing);
        if(st==kLocalBossDone||st==kLocalBossInProgress)return true;
        uint32_t text=0;
        if(const auto* menu=g.gossipMenu(10993);menu&&!menu->texts.empty())text=menu->texts.front().textId;
        sendGossipPage(*p,10993,{0},text,false);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t) override {
        auto* p=playerUnit(player);if(!p)return;
        g.gossipClose(*p);
        auto* lk=lichKing();
        if(!lk||bossState(icc3::kBossLichKing)==kLocalBossDone||bossState(icc3::kBossLichKing)==kLocalBossInProgress||events.has(evTalk1))return;
        if(isHeroic()&&!lichKingHeroicAvailable())return; // 4.1895 sGossipSelect: IsHeroic() && !DATA_LK_HC_AVAILABLE
        setNpcFlags(0);
        movePoint(1,icc3lk::kTirionIntro[0],icc3lk::kTirionIntro[1],icc3lk::kTirionIntro[2]);
        events.schedule(evTalk1,14000);events.schedule(evTalk2,48000);events.schedule(evCharge,53000);
        doActionOf(*lk,kActionStartIntro);
    }
    void doAction(int32_t action) override {
        if(action==kActionOutro){setUnitFlag(kLocalUnitFlagStunned,false);events.schedule(evOutro1,70000);events.schedule(evOutro2,95000);}
        else if(action==kActionOutroLast)talk(kSayOutro3);
        else if(action==PortTirionFordringTft::kActionStartIntro+100)setUnitFlag(kLocalUnitFlagStunned,true); // Ice Lock
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        switch(events.execute()) {
            case evTalk1:talk(kSayIntro1);break;
            case evTalk2:talk(kSayIntro2);break;
            case evCharge:movePoint(2,icc3lk::kTirionCharge[0],icc3lk::kTirionCharge[1],icc3lk::kTirionCharge[2]);break;
            case evOutro1:talk(kSayOutro1);break;
            case evOutro2:talk(kSayOutro2);break;
            default:break;
        }
    }
};

// port 36597 boss_the_lich_king Northrend/IcecrownCitadel/boss_the_lich_king.cpp
/// 4.1589 boss_the_lich_king (BossAI). Seated on the Frozen Throne, passive and immune to characters; his reset summons Highlord
/// Tirion Fordring when he is not there. The intro (from Tirion's gossip, see PortTirionFordringTft): his lines and walk down from the
/// throne; at its end he is attackable and pulls the zone. The pull needs his requirements (CheckRequiredBosses, else he evades).
/// Phase one: Berserk at 15 min (line, 47008), Shambling Horror at 15 s (60 s), Drudge Ghouls at 10 s (30 s), Infest at 5 s (22.5 s),
/// Necrotic Plague at 30-31 s (30-31 s, emote). Below 70 % (once not casting): he stops, walks to the centre and starts the first
/// transition - the Remorseless Winter line and aura (60 s), Quake at 62.5 s, Pain and Suffering at 3.5 s (1.75-2.25 s) at a random
/// character, an Ice Sphere at 8 s (7.5 s), a Raging Spirit at 4 s (20 s; 15 s below 40 %) on a random character. Quake: phase two -
/// Infest at 14 s, a Val'kyr Shadowguard at 20 s (45 s, line), Soul Reaper at 40 s (30.5 s, on his victim when in melee range, else
/// 1 s later), Defile at 38 s (32.5 s; at least 4 s from a Val'kyr, emote) at a random character, the quake line. Below 40 %: the second
/// transition (the Val'kyr despawn), then Quake: phase three - Soul Reaper 40 s, Defile 38 s, Vile Spirits at 20 s (30 s), Harvest
/// Soul at 14 s (75 s, line) on a random non-tank character within 55 yd. Below 10 %: the outro - everything stops and despawns, the
/// outro lines, then he is killed. A character below 700 high is killed every 5 s check (the fall off the platform). Slay and
/// berserk lines; his evade sets FAIL and despawns Tirion (re-summoned by his reset).
/// Deviations:
///  * Tirion's intro and his Ice Lock: see PortTirionFordringTft. The walk down is point moves along LichKingIntro.
///  * Infest 70541 (refused) is carried: 6598-7402 shadow at every character, then 1000 shadow per second, +15 % a tick, until the
///    character is above 90 % health (spell_the_lich_king_infest).
///  * Necrotic Plague 70337 / 70338 (refused) is carried (4.1899): 70337 on a random character on the platform (with the emote),
///    15 s, 50000 shadow every 5 s times its stacks. It is a disease the characters' dispels draw (addPortAura). Removed by
///    expiry or its host's death it jumps (spell_the_lich_king_necrotic_plague_aura / _jump_aura, 70338's conditions) to the
///    nearest character, Drudge Ghoul or Shambling Horror within 10 yd with one stack more (the first jump from 70337: 2);
///    dispelled it jumps with the stacks left (the first: 1). A creature host takes the ticks as the Lich King's damage. Each
///    landing is SetData(DATA_PLAGUE_STACK): the highest stack is GetData(70337) for Been Waiting a Long Time (30). Plague
///    Siphon is not carried.
///  * Summon Shambling Horror 70372 / Drudge Ghouls 70358 / 70359 / Summon Val'kyr 69037 / Summon Ice Sphere 69104 / Raging Spirit
///    69200 / 69201 / Vile Spirits 70498 (refused) are carried as the summons themselves: one Shambling Horror within 15 yd, three
///    Drudge Ghouls within 10 yd, one Val'kyr Shadowguard (10-man) within 10 yd, one Ice Sphere within 10 yd, a Raging Spirit at the
///    character, Vile Spirits within 15 yd one per 0.5 s tick of the 5 s aura (4.1899 spell_the_lich_king_vile_spirits_aura:
///    Is25ManRaid() every tick, ten; else ticks 1 and 6 skipped, eight). The witch doctor spawn visual and the emerge emote are not shown; the risen adds wait
///    5 s passive before they attack (StartMovementEvent).
///  * Remorseless Winter 68981 / 72259 (refused) is carried: for its 60 s every character within 45 yd of him takes 68983's 7069-7931
///    frost every second; no slow. Quake 72262 and the platform's edge collapsing are not carried.
///  * Pain and Suffering 72133 (refused) is carried: 2828-3172 shadow at every character in his 90° cone toward the target within
///    100 yd and 500 shadow a second for 3 s on them.
///  * Soul Reaper 69409 (refused) is carried: 50 % weapon damage as shadow at his victim and 50000 shadow 5 s later; his haste buff
///    69410 is not carried.
///  * Defile 72762 (refused, its creature 38757 and 72743 / 72754 / 72756) is carried as a patch at the character: every second every
///    character within 10 yd × the patch's scale takes 3000 shadow, and each tick that hits a character grows the scale by 10 %
///    (spell_the_lich_king_defile); it lasts until the phase ends or he dies.
///  * Harvest Soul 68980 (refused) is carried as its 7500 shadow per second for 6 s and its 6 s stun (the port's hold). 4.1899 the
///    normal Frostmourne room: a character that dies of it gives him Harvested Soul 72679 (+100 % damage done for 15 s, a
///    creature buff per soul; SAY_LK_FROSTMOURNE_KILL at most every 5 s); one alive 6.25 s after the cast (npc_strangulate_vehicle's
///    EVENT_TELEPORT) is taken into Frostmourne (Harvest Soul Teleport 72546: 514, -2523, 1051), where the instance's
///    EVENT_TELEPORT_TO_FROSMOURNE summons Terenas Menethil 36823 and the Spirit Warden 36824 for 65 s (see their ports).
///    ACTION_TELEPORT_BACK (Terenas): a living soul returns to the place it was taken from (SAY_LK_FROSTMOURNE_ESCAPE at most
///    every 5 s), a dead one gives him Harvested Soul. The lift itself (the vehicle's flight up to z 843) is not shown.
///  * The outro: Fury of Frostmourne 72350 (the raid's death and Terenas' mass resurrection), the break of Frostmourne, Terenas
///    Menethil 38579 and the movie are not carried - his outro lines are said over 90 s (the lines 14-21 at 2.6, 30, 39, 54, 65, 75,
///    80 and 85 s) and then he can be killed (he stays passive; Tirion's last line below 500000 health).
struct PortTheLichKing : LocalBossAI {
    enum : uint8_t { kSayIntro1=0, kSayIntro2=1, kSayIntro3=2, kSayRemorselessWinter=4, kSayQuake=5, kSaySummonValkyr=6, kSayHarvestSoul=7,
                     kSayFrostmourneEscape=8, kSayFrostmourneKill=9,
                     kSayKill=10, kSayBerserk=11, kEmoteDefileWarning=12, kEmoteNecroticPlague=13, kSayOutro1=14 };
    /// 4.1899 the normal Frostmourne room
    static constexpr int32_t kActionTeleportBack=-3659701,kActionFrostmourneIntro=-3659702;
    static constexpr float kSoulRoom[4]={514.f,-2523.f,1050.99f,3.1765f},kTerenasSpawn[4]={495.5542f,-2517.012f,1050.f,4.6993f},
                           kWardenSpawn[4]={495.3406f,-2529.983f,1050.f,1.5592f};
    struct Soul { uint64_t player; float x,y,z; uint32_t liftMs; bool inRoom; };
    std::vector<Soul> souls; uint32_t soulTalkMs=0;
    enum : uint32_t { evBerserk=1, evShambling=2, evDrudge=3, evInfest=4, evNecroticPlague=5, evQuake=6, evQuake2=7, evPainAndSuffering=8,
                      evIceSphere=9, evRagingSpirit=10, evDefile=11, evSoulReaper=12, evSoulReaperHit=13, evValkyr=14, evVileSpirits=15,
                      evHarvestSoul=16, evIntroMove=17, evIntroTalk2=18, evIntroFreeze=19, evIntroFinish=20, evOutroLine=21, evOutroKillable=22,
                      evShadowTrap=23, evHarvestSouls=24, evFrostmourneHeroic=25, evTeleportBack=26, evStartAttack=27 };
    /// 4.1899 the heroic Frostmourne room (EVENT_HARVEST_SOULS): every character on the platform is taken in (Harvest Souls
    /// Teleport 73655) to Terenas' room around (495.7, -2523.8, 1050) for 50 s while the Lich King stands passive (55 s, his
    /// Defile and Soul Reaper cancelled, the Vile Spirits held 52.5 s). Harvest Souls 73654 burns each taken character every
    /// second (RAID_MODE 2000 / 2000 / 2500 / 4000 as SpellDifficulty's rows give) until Terenas' Restore Souls 8 s in;
    /// Terenas Menethil 39217 comes at 6 s with his two lines; from then the Spirit Bombs (Summon Spirit Bomb 73581 at a random
    /// point every second, 74299 at a random taken character every 2 s) fall 3 s and burst 1 s later: Explosion 73576 within
    /// 10 yd (14138, 18850 in the 25-player heroic). At 50 s everyone goes back to the place it left; at 55 s he attacks again
    /// (Defile at once, Soul Reaper 7-12 s) and the next Harvest Souls comes 100-110 s after the last.
    /// Deviations: the room's own creatures are not used (the bombs are this port's), the Wicked Spirits are not carried.
    static constexpr float kFrostmourneRoom[3]={495.708f,-2523.760f,1050.f};
    struct Taken { uint64_t player; float x,y,z; };
    struct Bomb { float x,y,z; uint32_t ms; };
    std::vector<Taken> taken; std::vector<Bomb> bombs;
    bool frostmourne=false,soulsRestored=false; uint32_t soulsTickMs=1000,bombRandomMs=0,bombPlayerMs=0;
    /// 4.1895 a heroic Shadow Trap (Summon Shadow Trap 73539: npc 39137 at the platform's height): armed after 5 s, a character
    /// within 5 yd sets it off - Shadow Trap 73529's 23563 shadow at every character within 10 yd (its knockback is not
    /// applied) - and it goes; the first Remorseless Winter removes every trap (SpellHitTarget: DespawnEntry). A trap stands
    /// at most 60 s. The arming delay and trigger radius are this port's (the trigger's own periodic search is a spell script).
    struct Trap { float x,y,z; uint32_t armMs,lifeMs; };
    std::vector<Trap> traps;
    enum : uint32_t { kPointCenter1=1, kPointCenter2=2, kPointIntro0=3, kPointIntro1=4, kPointIntro2=5, kPointOutroCenter=6 };
    enum : uint8_t { kPhaseNone=0, kPhaseIntro=1, kPhaseOne=2, kPhaseTwo=3, kPhaseThree=4, kPhaseTransition=5, kPhaseOutro=7 };
    static constexpr uint8_t kGroupAbilities=1,kGroupVile=2;
    static constexpr uint32_t kOutroLineMs[8]={2600,30000,39000,54000,65000,75000,80000,85000};
    struct Dot { uint64_t player; uint32_t amount,tickMs,ticks,spell; };
    struct Defile { float x,y,z,scale; uint32_t tickMs; };
    uint8_t phase=kPhaseNone,outroLine=0;
    uint32_t winterMs=0,winterTickMs=1000,positionCheckMs=5000;
    uint64_t soulReaperTarget=0;
    bool tirionLastLine=false;
    std::vector<Dot> dots,infests;
    std::vector<Defile> defiles;
    std::vector<std::pair<uint64_t,uint32_t>> harvest; // character, ticks left
    uint32_t harvestTickMs=1000;
    std::vector<std::pair<uint64_t,uint32_t>> risen; // a risen add's passive wait
    uint32_t vileSpiritExplosions=0; // 4.1899 _vileSpiritExplosions: SetData(DATA_VILE) from a bursting Vile Spirit
    void setData(uint32_t type,uint32_t) override {if(type==45814622u)++vileSpiritExplosions;}
    uint32_t getData(uint32_t type) override {
        if(type==70337u)return plagueStack; // DATA_PLAGUE_STACK
        return type==45814622u?vileSpiritExplosions:0u; // DATA_VILE
    }
    // Necrotic Plague carried: its hosts (a character or a Drudge Ghoul / Shambling Horror).
    static constexpr uint32_t kPlague=70337,kPlagueJump=70338;
    struct Plague { uint64_t host; bool npcHost,initial; uint8_t stacks; uint32_t msLeft,tickMs; };
    std::vector<Plague> plagues;
    uint32_t plagueStack=0; // _plagueStack (the highest)
    void clearPlagues(){for(const auto& pl:plagues)if(!pl.npcHost)removePortAura(pl.host,pl.initial?kPlague:kPlagueJump);plagues.clear();}
    void landPlague(uint64_t host,bool npcHost,bool initial,uint8_t stacks) {
        stacks=std::max<uint8_t>(1,stacks);
        plagues.push_back({host,npcHost,initial,stacks,15000,5000});
        if(!npcHost)addPortAura(host,initial?kPlague:kPlagueJump,3,stacks); // DISPEL_DISEASE
        plagueStack=std::max<uint32_t>(plagueStack,stacks); // the jump aura's OnApply: SetData(DATA_PLAGUE_STACK, stacks)
    }
    /// The plague leaves `from`: 70338 at the nearest player / Drudge Ghoul / Shambling Horror within 10 yd.
    void jumpPlague(const Plague& from,bool dispelled,uint32_t dispelledStacks) {
        float x=0,y=0,z=0;
        if(from.npcHost){auto* n=g.npc(from.host);if(!n)return;x=n->x;y=n->y;z=n->z;}
        else {auto* p=playerUnit(from.host);if(!p)return;x=p->x;y=p->y;z=p->z;}
        uint64_t best=0;bool bestNpc=false;float bd=10.f*10.f;
        for(auto* p:icc::instancePlayers(*this))if(p->guid!=from.host&&!p->dead){const float d=distance2(p->x,p->y,p->z,x,y,z);if(d<=bd){bd=d;best=p->guid;bestNpc=false;}}
        for(const uint32_t e:{icc3::kDrudgeGhoul,icc3::kShambling})for(auto* n:creaturesWithEntry(e))
            if(!n->dead&&n->guid!=from.host){const float d=distance2(n->x,n->y,n->z,x,y,z);if(d<=bd){bd=d;best=n->guid;bestNpc=true;}}
        if(!best)return;
        const int base=from.initial?1:from.stacks; // 70337's jump carries no stack value (1)
        const int stacks=dispelled?(from.initial?1:std::max(1,base-int(dispelledStacks))):base+1; // AddMissingStack: +1 unless dispelled
        landPlague(best,bestNpc,false,uint8_t(std::min(stacks,255)));
    }
    void portAuraDispelled(uint64_t target,uint32_t spell,uint32_t stacks,uint64_t) override {
        if(spell!=kPlague&&spell!=kPlagueJump)return;
        const auto it=std::find_if(plagues.begin(),plagues.end(),[&](const Plague& pl){return !pl.npcHost&&pl.host==target;});
        if(it==plagues.end())return;
        const Plague from=*it;plagues.erase(it);
        jumpPlague(from,true,stacks);
    }
    void plagueTick(uint32_t diff) {
        std::vector<Plague> ended;
        for(auto it=plagues.begin();it!=plagues.end();) {
            auto& pl=*it;
            LocalRealmPlayer* p=pl.npcHost?nullptr:playerUnit(pl.host);
            LocalRealmNpc* n=pl.npcHost?g.npc(pl.host):nullptr;
            const bool gone=pl.npcHost?(!n||n->npcUnsummoned):(!p||p->mapId!=me().mapId||p->instanceId!=me().instanceId);
            if(gone){if(!pl.npcHost)removePortAura(pl.host,pl.initial?kPlague:kPlagueJump);it=plagues.erase(it);continue;}
            const bool died=pl.npcHost?n->dead:p->dead;
            if(!died) {
                if(pl.tickMs>diff)pl.tickMs-=diff;
                else {
                    pl.tickMs+=5000;
                    const uint32_t amount=50000u*pl.stacks;
                    if(p)icc::carriedDamage(*this,*p,pl.initial?kPlague:kPlagueJump,32,amount);
                    else g.damageNpcByNpc(*n,me(),amount,LocalMeleeOutcome::Hit,players(),kPlagueJump,32,true,true);
                }
                pl.msLeft=pl.msLeft>diff?pl.msLeft-diff:0;
            }
            const bool deadNow=pl.npcHost?n->dead:p->dead;
            if(deadNow||!pl.msLeft) { // AURA_REMOVE_BY_DEATH / BY_EXPIRE
                if(!pl.npcHost)removePortAura(pl.host,pl.initial?kPlague:kPlagueJump);
                ended.push_back(pl);it=plagues.erase(it);continue;
            }
            ++it;
        }
        for(const auto& pl:ended)jumpPlague(pl,false,0);
    }
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        if(engaged()||me().dead)return;
        phase=kPhaseNone;outroLine=0;winterMs=0;vileSpiritExplosions=0;plagueStack=0;clearPlagues();dots.clear();infests.clear();defiles.clear();harvest.clear();risen.clear();tirionLastLine=false;traps.clear();
        returnTaken();bombs.clear();frostmourne=false;returnSouls();
        invincible=true;sightAggro=false;setReactState(0);holdChase(false);setUnitFlag(kLocalUnitFlagImmuneToPc,true);
        if(!icc2::first(*this,icc3::kTirion))
            summon(icc3::kTirion,icc3lk::kTirionSpawn[0],icc3lk::kTirionSpawn[1],icc3lk::kTirionSpawn[2],icc3lk::kTirionSpawn[3],kLocalSummonManual,0);
    }
    LocalRealmNpc* tirion(){return icc2::first(*this,icc3::kTirion);}
    void doAction(int32_t action) override {
        if(action==kActionTeleportBack) { // 4.1899 ACTION_TELEPORT_BACK (the normal room)
            for(const auto& so:souls)if(so.inRoom)if(auto* p=playerUnit(so.player)) {
                if(p->dead)harvestedSoul();
                else {
                    g.uld5TeleportPlayer(*p,so.x,so.y,so.z,p->orientation);
                    if(!isHeroic()&&phase!=kPhaseOutro&&engaged()&&!soulTalkMs){talk(kSayFrostmourneEscape);soulTalkMs=5000;}
                }
            }
            std::erase_if(souls,[](const Soul& so){return so.inRoom;});
            return;
        }
        if(action!=PortTirionFordringTft::kActionStartIntro||phase!=kPhaseNone)return;
        phase=kPhaseIntro;
        talk(kSayIntro1);
        events.schedule(evIntroMove,3000);events.schedule(evIntroTalk2,23000);events.schedule(evIntroFreeze,54000);events.schedule(evIntroFinish,55000);
    }
    void justEngagedWith(uint64_t) override {
        if(!icc3::lichKingReady(*this)){enterEvadeModeOf(me());return;}
        phase=kPhaseOne;
        _justEngagedWith();
        events.schedule(evBerserk,900000);
        events.schedule(evShambling,15000,kGroupAbilities);events.schedule(evDrudge,10000,kGroupAbilities);
        events.schedule(evInfest,5000,kGroupAbilities);events.schedule(evNecroticPlague,urand(30000,31000),kGroupAbilities);
        if(isHeroic())events.schedule(evShadowTrap,15500,kGroupAbilities); // 4.1895 IsHeroic(): EVENT_SHADOW_TRAP
    }
    void enterEvadeMode() override {
        if(phase==kPhaseOutro)return;
        clearPlagues();
        setBossState(icc3::kBossLichKing,kLocalBossFail);
        if(auto* t=tirion())despawnOrUnsummon(*t);
        LocalBossAI::enterEvadeMode();
    }
    void justDied(uint64_t) override {_justDied();defiles.clear();returnTaken();returnSouls();clearPlagues();}
    /// 4.1899 the souls back where they were taken from (the wipe or his death; their Terenas and warden time out).
    void returnSouls() {
        for(const auto& s:souls)if(auto* p=playerUnit(s.player)){releasePlayer(p->guid,68980);if(s.inRoom&&!p->dead)g.uld5TeleportPlayer(*p,s.x,s.y,s.z,p->orientation);}
        souls.clear();
    }
    /// Harvested Soul 72679 on him (the soul's cast with his original caster): +100 % damage done for 15 s.
    void harvestedSoul() {
        LocalNpcBuff b;b.spellId=72679;b.remainingMs=b.durationMs=15000;b.casterGuid=me().guid;b.damagePct=100;b.damagePctSchool=127;
        me().npcBuffs.push_back(b);
        if(!isHeroic()&&phase!=kPhaseOutro&&engaged()&&!soulTalkMs){talk(kSayFrostmourneKill);soulTalkMs=5000;}
    }
    void soulsTick(uint32_t diff) {
        if(soulTalkMs)soulTalkMs=soulTalkMs>diff?soulTalkMs-diff:0;
        for(auto& s:souls) {
            if(s.inRoom)continue;
            auto* p=playerUnit(s.player);
            if(!p||p->dead){harvestedSoul();s.player=0;continue;} // AURA_REMOVE_BY_DEATH
            if(s.liftMs>diff){s.liftMs-=diff;continue;}
            s.liftMs=0;s.inRoom=true;
            g.uld5TeleportPlayer(*p,kSoulRoom[0],kSoulRoom[1],kSoulRoom[2],kSoulRoom[3]);
            auto* t=summon(36823,kTerenasSpawn[0],kTerenasSpawn[1],kTerenasSpawn[2],kTerenasSpawn[3],kLocalSummonTimed,65000);
            summon(36824,kWardenSpawn[0],kWardenSpawn[1],kWardenSpawn[2],kWardenSpawn[3],kLocalSummonTimed,65000);
            if(t)doActionOf(*t,kActionFrostmourneIntro);
        }
        std::erase_if(souls,[](const Soul& s){return !s.player;});
    }
    /// 4.1899 the taken characters back where they left (Harvest Soul Teleport Back 72597).
    void returnTaken() {
        for(const auto& t:taken)if(auto* p=playerUnit(t.player);p&&!p->dead)g.uld5TeleportPlayer(*p,t.x,t.y,t.z,p->orientation);
        taken.clear();
    }
    void frostmourneTick(uint32_t diff) {
        if(!soulsRestored) {
            if(soulsTickMs>diff)soulsTickMs-=diff;
            else {
                soulsTickMs=1000;
                const uint32_t amount=raidMode<uint32_t>(2000,2000,2500,4000); // [spell-difficulty value] 73654's rows
                for(const auto& t:taken)if(auto* p=playerUnit(t.player);p&&!p->dead)icc::carriedDamage(*this,*p,73654,32,amount);
            }
        }
        const auto drop=[&](float x,float y){bombs.push_back({x,y,kFrostmourneRoom[2],4000});}; // 3 s falling, then 1 s
        if(bombRandomMs){if(bombRandomMs>diff)bombRandomMs-=diff;else{bombRandomMs=1000;const float a=float(urand(0,628))/100.f,d=float(urand(0,2000))/100.f;
            drop(kFrostmourneRoom[0]+std::cos(a)*d,kFrostmourneRoom[1]+std::sin(a)*d);}}
        if(bombPlayerMs){if(bombPlayerMs>diff)bombPlayerMs-=diff;else{bombPlayerMs=2000;
            std::vector<LocalRealmPlayer*> in;for(const auto& t:taken)if(auto* p=playerUnit(t.player);p&&!p->dead)in.push_back(p);
            if(!in.empty()){auto* p=in[urand(0,uint32_t(in.size()-1))];drop(p->x,p->y);}}}
        for(auto& b:bombs) {
            if(b.ms>diff){b.ms-=diff;continue;}
            b.ms=0;
            const uint32_t amount=raidMode<uint32_t>(14138,14138,14138,18850); // [spell-difficulty value] 73576's rows
            for(const auto& t:taken)if(auto* p=playerUnit(t.player);p&&!p->dead&&icc::dist2d(p->x,p->y,b.x,b.y)<=10.f)icc::carriedDamage(*this,*p,73576,32,amount);
        }
        std::erase_if(bombs,[](const Bomb& b){return !b.ms;});
    }
    void killedUnit(uint64_t v) override {if(phase!=kPhaseOutro&&playerUnit(v))talk(kSayKill,v);}
    void justSummoned(LocalRealmNpc& s) override {
        if(s.entry==icc3::kTirion)return; // not a summon of the encounter (BossAI::JustSummoned is not called for him)
        LocalBossAI::justSummoned(s);
        if(s.entry==icc3::kShambling||s.entry==icc3::kDrudgeGhoul) {
            s.homeX=icc3lk::kCenter[0];s.homeY=icc3lk::kCenter[1];s.homeZ=icc3lk::kCenter[2];
            s.npcReactState=0;risen.push_back({s.guid,5000});
        }
    }
    void transition(uint32_t point) {
        phase=kPhaseTransition;
        setReactState(0);holdChase(true);interruptNonMeleeSpells();
        events.cancelGroup(kGroupAbilities);
        movePoint(point,icc3lk::kCenter[0],icc3lk::kCenter[1],icc3lk::kCenter[2]);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(phase==kPhaseOne&&healthBelowPctDamaged(70,damage)&&!casting()){transition(kPointCenter1);return;}
        if(phase==kPhaseTwo&&healthBelowPctDamaged(40,damage)&&!casting()){transition(kPointCenter2);return;}
        if(phase==kPhaseThree&&healthBelowPctDamaged(10,damage)&&!casting()) {
            phase=kPhaseOutro;outroLine=0;
            events.reset();despawnSummons();defiles.clear();dots.clear();infests.clear();harvest.clear();winterMs=0;
            setReactState(0);holdChase(true);interruptNonMeleeSpells();
            events.schedule(evOutroLine,kOutroLineMs[0]);events.schedule(evOutroKillable,90000);
            if(auto* t=tirion())doActionOf(*t,PortTirionFordringTft::kActionOutro);
            return;
        }
        if(phase==kPhaseOutro&&!invincible&&!tirionLastLine&&me().health<500000) {
            tirionLastLine=true;
            if(auto* t=tirion())doActionOf(*t,PortTirionFordringTft::kActionOutroLast);
        }
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        switch(id) {
            case kPointIntro0:movePoint(kPointIntro1,icc3lk::kLichKingIntro[1][0],icc3lk::kLichKingIntro[1][1],icc3lk::kLichKingIntro[1][2]);break;
            case kPointIntro1:movePoint(kPointIntro2,icc3lk::kLichKingIntro[2][0],icc3lk::kLichKingIntro[2][1],icc3lk::kLichKingIntro[2][2]);break;
            case kPointCenter1:
            case kPointCenter2:
                setFacing(0.f);talk(kSayRemorselessWinter);
                winterMs=60000;winterTickMs=1000;traps.clear(); // 4.1895 Remorseless Winter: DespawnEntry(NPC_SHADOW_TRAP_TRIGGER)
                if(id==kPointCenter2)for(auto* v:creaturesWithEntry(icc3::kValkyr))despawnOrUnsummon(*v);
                events.schedule(id==kPointCenter1?evQuake:evQuake2,62500);
                events.schedule(evPainAndSuffering,3500,kGroupAbilities);
                events.schedule(evIceSphere,8000,kGroupAbilities);
                events.schedule(evRagingSpirit,4000,kGroupAbilities);
                break;
            default:break;
        }
    }
    LocalRealmNpc* summonNear(uint32_t e,float radius,uint32_t type=kLocalSummonTimedOrDead,uint32_t ms=600000) {
        const float a=float(urand(0,628))/100.f,d=float(urand(0,uint32_t(radius*100.f)))/100.f;
        return summon(e,me().x+d*std::cos(a),me().y+d*std::sin(a),icc3lk::kPlatformZ,a,type,ms);
    }
    std::vector<LocalRealmPlayer*> platformPlayers(){std::vector<LocalRealmPlayer*> o;for(auto* p:icc::instancePlayers(*this))if(icc3lk::onPlatform(*p))o.push_back(p);return o;}
    void timers(uint32_t diff) {
        auto& m=me();
        if(positionCheckMs>diff)positionCheckMs-=diff;
        else {positionCheckMs=5000;for(auto* p:icc::instancePlayers(*this))if(p->z<700.f)icc3::killPlayer(*this,*p,72350);}
        for(auto it=risen.begin();it!=risen.end();) {
            it->second=it->second>diff?it->second-diff:0;
            if(it->second){++it;continue;}
            if(auto* s=creatureUnit(it->first);s&&!s->dead){s->npcReactState=2;doZoneInCombat(s);}
            it=risen.erase(it);
        }
        if(winterMs) {
            winterMs=winterMs>diff?winterMs-diff:0;
            if(winterTickMs>diff)winterTickMs-=diff;
            else {winterTickMs=1000;for(auto* p:icc::instancePlayers(*this))if(distance2(p->x,p->y,p->z,m.x,m.y,m.z)<=2025.f)icc::carriedDamage(*this,*p,68983,16,7069,7931);}
        }
        for(auto& t:traps) { // 4.1895 the heroic Shadow Traps
            t.lifeMs=t.lifeMs>diff?t.lifeMs-diff:0;
            if(t.armMs){t.armMs=t.armMs>diff?t.armMs-diff:0;continue;}
            bool fired=false;
            for(auto* p:icc::instancePlayers(*this))if(icc::dist2d(p->x,p->y,t.x,t.y)<=5.f&&std::fabs(p->z-t.z)<10.f){fired=true;break;}
            if(!fired)continue;
            for(auto* p:icc::instancePlayers(*this))if(icc::dist2d(p->x,p->y,t.x,t.y)<=10.f&&std::fabs(p->z-t.z)<10.f)icc::carriedDamage(*this,*p,73529,32,23563);
            t.lifeMs=0;
        }
        std::erase_if(traps,[](const Trap& t){return !t.lifeMs;});
        for(auto& d:dots) {
            if(d.tickMs>diff){d.tickMs-=diff;continue;}
            d.tickMs=1000;--d.ticks;
            if(auto* p=playerUnit(d.player);p&&!p->dead)icc::carriedDamage(*this,*p,d.spell,32,d.amount);
        }
        std::erase_if(dots,[](const Dot& d){return !d.ticks;});
        for(auto& d:infests) {
            if(d.tickMs>diff){d.tickMs-=diff;continue;}
            d.tickMs=1000;
            auto* p=playerUnit(d.player);
            if(!p||p->dead||p->health>uint64_t(p->maxHealth)*9u/10u){d.ticks=0;continue;}
            icc::carriedDamage(*this,*p,70541,32,d.amount);
            d.amount=uint32_t(float(d.amount)*1.15f);
        }
        std::erase_if(infests,[](const Dot& d){return !d.ticks;});
        for(auto& f:defiles) {
            if(f.tickMs>diff){f.tickMs-=diff;continue;}
            f.tickMs=1000;
            bool hit=false;
            for(auto* p:icc::instancePlayers(*this))
                if(icc::dist2d(p->x,p->y,f.x,f.y)<=10.f*f.scale&&std::fabs(p->z-f.z)<10.f){icc::carriedDamage(*this,*p,72754,32,3000);hit=true;}
            if(hit)f.scale*=1.1f;
        }
        if(frostmourne)frostmourneTick(diff);
        soulsTick(diff);
        if(!harvest.empty()) {
            if(harvestTickMs>diff)harvestTickMs-=diff;
            else {
                harvestTickMs=1000;
                for(auto& h:harvest)if(auto* p=playerUnit(h.first);p&&!p->dead&&h.second){icc::carriedDamage(*this,*p,68980,32,7500);--h.second;}
                std::erase_if(harvest,[](const auto& h){return !h.second;});
            }
        }
    }
    void updateAI(uint32_t diff) override {
        if(phase==kPhaseNone)return;
        if(phase==kPhaseIntro||phase==kPhaseOutro)clearPlagues();else plagueTick(diff); // 4.1899 Necrotic Plague carried
        if(phase==kPhaseIntro||phase==kPhaseOutro) {
            events.update(diff);
            while(const uint32_t id=events.execute()) {
                switch(id) {
                    case evIntroMove:movePoint(kPointIntro0,icc3lk::kLichKingIntro[0][0],icc3lk::kLichKingIntro[0][1],icc3lk::kLichKingIntro[0][2]);break;
                    case evIntroTalk2:talk(kSayIntro2);break;
                    case evIntroFreeze:talk(kSayIntro3);if(auto* t=tirion())doActionOf(*t,PortTirionFordringTft::kActionStartIntro+100);break;
                    case evIntroFinish:
                        setUnitFlag(kLocalUnitFlagImmuneToPc,false);setReactState(2);sightAggro=true;setHomeHere();
                        setInCombatWithZone();
                        if(!engaged())enterEvadeModeOf(me());
                        break;
                    case evOutroLine:
                        talk(uint8_t(kSayOutro1+outroLine));
                        if(outroLine==4)movePoint(kPointOutroCenter,icc3lk::kCenter[0],icc3lk::kCenter[1],icc3lk::kCenter[2]);
                        if(++outroLine<8)events.schedule(evOutroLine,kOutroLineMs[outroLine]-kOutroLineMs[outroLine-1]);
                        break;
                    case evOutroKillable:invincible=false;break;
                    default:break;
                }
            }
            if(phase==kPhaseIntro||!updateVictim())return;
            return;
        }
        if(!updateVictim())return;
        events.update(diff);
        timers(diff);
        scheduler.update(diff); // 4.1871 the 25-player Val'kyr ticks
        if(casting()&&phase!=kPhaseTransition)return;
        while(const uint32_t id=events.execute()) {
            auto& m=me();
            switch(id) {
                case evBerserk:talk(kSayBerserk);doCastSelf(icc3::kBerserk2,true);break;
                case evQuake:
                case evQuake2:
                    phase=id==evQuake?kPhaseTwo:kPhaseThree;
                    winterMs=0;defiles.clear();
                    events.cancelGroup(kGroupAbilities);
                    if(id==evQuake) {
                        events.schedule(evInfest,14000,kGroupAbilities);events.schedule(evValkyr,20000,kGroupAbilities);
                    } else {
                        events.schedule(evVileSpirits,20000,kGroupVile);
                        events.schedule(isHeroic()?evHarvestSouls:evHarvestSoul,14000,kGroupAbilities); // 4.1899 IsHeroic() ? EVENT_HARVEST_SOULS : EVENT_HARVEST_SOUL
                    }
                    events.schedule(evSoulReaper,40000,kGroupAbilities);events.schedule(evDefile,38000,kGroupAbilities);
                    setFacing(0.f);talk(kSayQuake);
                    setReactState(2);holdChase(false);
                    break;
                case evShambling:summonNear(icc3::kShambling,15.f);events.schedule(evShambling,60000,kGroupAbilities);break;
                case evShadowTrap: { // ShadowTrapLKTargetSelector: a random character on the platform, not his victim, within 100 yd
                    const uint64_t tank=me().targetGuid;
                    auto picks=icc2::randomPlayers(*this,1,[&](const LocalRealmPlayer& p){return p.guid!=tank&&icc3lk::onPlatform(p)&&
                        distance2(p.x,p.y,p.z,me().x,me().y,me().z)<=100.f*100.f;});
                    if(!picks.empty())traps.push_back({picks[0]->x,picks[0]->y,icc3lk::kPlatformZ,5000,60000});
                    events.schedule(evShadowTrap,15500,kGroupAbilities);
                    break;
                }
                case evDrudge:for(int i=0;i<3;++i)summonNear(icc3::kDrudgeGhoul,10.f);events.schedule(evDrudge,30000,kGroupAbilities);break;
                case evInfest:
                    for(auto* p:icc::instancePlayers(*this)) {
                        icc::carriedDamage(*this,*p,70541,32,6598,7402);
                        std::erase_if(infests,[&](const Dot& d){return d.player==p->guid;});
                        infests.push_back({p->guid,1000,1000,1,70541});
                    }
                    events.schedule(evInfest,22500,kGroupAbilities);
                    break;
                case evNecroticPlague: {
                    auto picks=icc2::randomPlayers(*this,1,[&](const LocalRealmPlayer& p){return icc3lk::onPlatform(p);});
                    if(!picks.empty()){
                        talk(kEmoteNecroticPlague,picks[0]->guid);landPlague(picks[0]->guid,false,true,1);
                        events.schedule(evNecroticPlague,urand(30000,31000),kGroupAbilities);
                    }
                    else events.schedule(evNecroticPlague,5000,kGroupAbilities);
                    break;
                }
                case evPainAndSuffering: {
                    auto picks=icc2::randomPlayers(*this,1,[](const LocalRealmPlayer&){return true;});
                    if(!picks.empty()) {
                        setFacing(angleTo(picks[0]->guid));
                        for(auto* p:icc::instancePlayers(*this)) {
                            if(!icc3::inCone(m,p->x,p->y,100.f,float(M_PI)/4.f))continue;
                            icc::carriedDamage(*this,*p,72133,32,2828,3172);
                            dots.push_back({p->guid,500,1000,3,72133});
                        }
                    }
                    events.repeat(isHeroic()?urand(1250,1750):urand(1750,2250)); // 4.1871 IsHeroic() ? 1.25-1.75 s : 1.75-2.25 s
                    break;
                }
                case evIceSphere:summonNear(icc3::kIceSphere,10.f,kLocalSummonTimedOrDead,60000);events.schedule(evIceSphere,7500,kGroupAbilities);break;
                case evRagingSpirit: {
                    auto picks=icc2::randomPlayers(*this,1,[&](const LocalRealmPlayer& p){return distance2(p.x,p.y,p.z,m.x,m.y,m.z)<=10000.f;});
                    if(!picks.empty())summon(icc3::kRagingSpirit,picks[0]->x,picks[0]->y,picks[0]->z,picks[0]->orientation,kLocalSummonTimedOrDead,600000);
                    events.schedule(evRagingSpirit,healthAbovePct(40)?20000:15000,kGroupAbilities);
                    break;
                }
                case evDefile: {
                    const uint32_t untilValkyr=events.timeUntil(evValkyr);
                    if(untilValkyr<5000) {
                        if(untilValkyr<3500){events.schedule(evDefile,untilValkyr+(is25ManRaid()?5000:4000),kGroupAbilities);break;} // 4.1871 Is25ManRaid() ? 5s : 4s
                        events.reschedule(evValkyr,5000,kGroupAbilities);
                    }
                    auto picks=icc2::randomPlayers(*this,1,[&](const LocalRealmPlayer& p){return icc3lk::onPlatform(p);});
                    if(!picks.empty()) {
                        talk(kEmoteDefileWarning);
                        defiles.push_back({picks[0]->x,picks[0]->y,icc3lk::kPlatformZ,1.f,2000}); // after Defile's 2 s cast
                        events.schedule(evDefile,32500,kGroupAbilities);
                    } else events.schedule(evDefile,1000,kGroupAbilities);
                    break;
                }
                case evSoulReaper:
                    if(victim()&&withinMeleeRange(victim())) {
                        if(auto* v=playerUnit(victim())) {
                            if(const auto* def=g.content->npc(m.entry))
                                g.soloUnscaledHit([&]{icc::carriedDamage(*this,*v,69409,32,uint32_t(std::min<uint64_t>(uint64_t(g.npcMeleeDamage(m,g.npcWeaponRoll(m,*def)))/2u,1000000u)));}); /* Solo-Balance: a share of health or an already scaled amount, never scaled again */
                            soulReaperTarget=v->guid;events.schedule(evSoulReaperHit,5000);
                        }
                        events.schedule(evSoulReaper,30500,kGroupAbilities);
                    } else events.schedule(evSoulReaper,1000,kGroupAbilities);
                    break;
                case evSoulReaperHit:if(auto* v=playerUnit(soulReaperTarget);v&&!v->dead)icc::carriedDamage(*this,*v,69409,32,50000);break;
                case evValkyr:
                    talk(kSaySummonValkyr);
                    // Is25ManRaid() ? Summon Val'kyr Periodic 74361 (69037 every 1 s for 3 s: three) : Summon Val'kyr 69037 (one).
                    if(is25ManRaid())for(uint32_t i=1;i<=3;++i)scheduler.schedule(1000*i,[this](LocalTaskContext&){summonNear(icc3::kValkyr,10.f,kLocalSummonTimedOrDead,120000);});
                    else summonNear(icc3::kValkyr,10.f,kLocalSummonTimedOrDead,120000);
                    events.schedule(evValkyr,45000,kGroupAbilities);
                    {const uint32_t minTime=is25ManRaid()?5000:4000; // 4.1871 Is25ManRaid() ? 5s : 4s
                     if(events.timeUntil(evDefile)<minTime)events.reschedule(evDefile,minTime,kGroupAbilities);}
                    break;
                case evVileSpirits:
                    for(uint32_t tick=1;tick<=10;++tick)if(is25ManRaid()||(tick-1)%5) // 4.1899 the aura's 0.5 s ticks
                        scheduler.schedule(500*tick,[this](LocalTaskContext&){summonNear(icc3::kVileSpirit,15.f,kLocalSummonTimedOrDead,60000);});
                    events.schedule(evVileSpirits,30000,kGroupVile);
                    break;
                case evHarvestSouls: { // 4.1899 heroic
                    talk(kSayHarvestSoul);
                    frostmourne=true;soulsRestored=false;soulsTickMs=1000;bombs.clear();bombRandomMs=bombPlayerMs=0;
                    setReactState(0);holdChase(true); // AttackStop: no swings while frostmourne (below)
                    events.cancel(evDefile);events.cancel(evSoulReaper);
                    events.delayEvents(52500,kGroupVile);
                    returnTaken();
                    for(auto* p:icc::instancePlayers(*this))if(icc3lk::onPlatform(*p)) {
                        taken.push_back({p->guid,p->x,p->y,p->z});
                        const float a=float(urand(0,628))/100.f,d=float(urand(0,1000))/100.f;
                        g.uld5TeleportPlayer(*p,kFrostmourneRoom[0]+std::cos(a)*d,kFrostmourneRoom[1]+std::sin(a)*d,kFrostmourneRoom[2],p->orientation);
                    }
                    events.schedule(evFrostmourneHeroic,6000,kGroupAbilities);
                    events.schedule(evTeleportBack,50000);events.schedule(evStartAttack,55000);
                    events.schedule(evHarvestSouls,urand(100000,110000),kGroupAbilities);
                    break;
                }
                case evFrostmourneHeroic:
                    if(auto* t=summon(39217,kFrostmourneRoom[0],kFrostmourneRoom[1],kFrostmourneRoom[2],0.f,kLocalSummonTimed,55000)) {
                        const uint64_t id=t->guid;
                        scheduler.schedule(2000,[this,id](LocalTaskContext&){if(auto* tt=g.npc(id))talkOf(*tt,0);soulsRestored=true;}); // Restore Souls 73650
                        scheduler.schedule(11000,[this,id](LocalTaskContext&){if(auto* tt=g.npc(id))talkOf(*tt,1);});
                    }
                    bombRandomMs=1000;bombPlayerMs=2000;
                    break;
                case evTeleportBack:returnTaken();bombs.clear();bombRandomMs=bombPlayerMs=0;soulsRestored=true;break;
                case evStartAttack:
                    frostmourne=false;setReactState(2);holdChase(false);
                    if(phase==kPhaseThree){events.schedule(evDefile,0,kGroupAbilities);events.schedule(evSoulReaper,urand(7000,12000),kGroupAbilities);}
                    break;
                case evHarvestSoul: {
                    auto picks=icc2::randomPlayers(*this,1,[&](const LocalRealmPlayer& p){
                        return p.guid!=victim()&&icc3lk::onPlatform(p)&&distance2(p.x,p.y,p.z,m.x,m.y,m.z)<=3025.f;});
                    if(!picks.empty()) {
                        talk(kSayHarvestSoul);harvest.push_back({picks[0]->guid,6});events.schedule(evHarvestSoul,75000,kGroupAbilities);
                        holdPlayer(*picks[0],68980,6000); // 4.1899 its MOD_STUN; the vehicle's lift and the teleport 6.25 s later
                        souls.push_back({picks[0]->guid,picks[0]->x,picks[0]->y,picks[0]->z,6250,false});
                    }
                    else events.schedule(evHarvestSoul,10000,kGroupAbilities);
                    break;
                }
                default:break;
            }
            if(casting()&&phase!=kPhaseTransition)return;
        }
        if(phase==kPhaseTransition)return;
        if(frostmourne)return; // 4.1899 passive in the Frostmourne phase (SetReactState(REACT_PASSIVE), AttackStop)
        doMeleeAttackIfReady();
    }
};

// port 37698 npc_shambling_horror_icc Northrend/IcecrownCitadel/boss_the_lich_king.cpp
/// 4.1589 npc_shambling_horror_icc (ScriptedAI): Shockwave at 20-25 s (20-25 s) at its victim, Enrage at 11-14 s (20-25 s).
/// Deviations: Shockwave 72149 (refused) is carried as 150 % weapon damage (its SPELL_EFFECT_WEAPON_PERCENT_DAMAGE) at every
/// character in its 90° front cone within 20 yd; Enrage 72143 is not cast (its damage and attack speed buff has no reading here);
/// 4.1895 Frenzy 28747 (heroic only): DamageTaken below 20 % (HealthBelowPctDamaged), cast once on itself.
struct PortShamblingHorrorIcc : LocalCreatureAI {
    enum : uint32_t { evShockwave=1, evEnrage=2, kFrenzy=28747 };
    bool frenzied=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {frenzied=false;events.reset();events.schedule(evShockwave,urand(20000,25000));events.schedule(evEnrage,urand(11000,14000));}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        auto& m=me();
        if(!frenzied&&isHeroic()&&m.health>damage&&uint64_t(m.health-damage)*100u<uint64_t(m.maxHealth)*20u){frenzied=true;doCastSelf(kFrenzy,true);}
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evShockwave: {
                auto& m=me();
                if(victim())setFacing(angleTo(victim()));
                if(const auto* def=g.content->npc(m.entry)) {
                    const uint32_t raw=uint32_t(std::min<uint64_t>(uint64_t(g.npcMeleeDamage(m,g.npcWeaponRoll(m,*def)))*3u/2u,1000000u));
                    for(auto* p:icc::instancePlayers(*this))if(icc3::inCone(m,p->x,p->y,20.f,float(M_PI)/4.f))icc::carriedDamage(*this,*p,72149,1,raw);
                }
                events.repeat(urand(20000,25000));
                break;
            }
            case evEnrage:events.repeat(urand(20000,25000));break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 36633 npc_icc_ice_sphere Northrend/IcecrownCitadel/boss_the_lich_king.cpp
/// 4.1589 npc_icc_ice_sphere: it picks a random character on the platform and follows it; touching it (within 1 yd) it bursts - Ice
/// Burst at every character within 10 yd - and despawns.
/// Deviations: Ice Burst 69108 (refused) is carried as its 9425-10575 frost, no knockback; Ice Pulse 69091 / 69092 / 69099 (the
/// periodic knockback on its target) is not carried; the sphere follows at its own run speed.
struct PortIccIceSphere : LocalCreatureAI {
    uint64_t target=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);target=0;}
    void updateAI(uint32_t) override {
        auto& m=me();
        if(m.dead)return;
        auto* p=playerUnit(target);
        if(!p||p->dead) {
            auto picks=icc2::randomPlayers(*this,1,[](const LocalRealmPlayer& c){return icc3lk::onPlatform(c);});
            if(picks.empty())return;
            target=picks[0]->guid;moveFollow(target,0.01f,0.f);
            return;
        }
        if(distance2(m.x,m.y,m.z,p->x,p->y,p->z)>1.5f*1.5f)return;
        icc2::damageAround(*this,m.x,m.y,m.z,10.f,69108,16,9425,10575);
        despawnOrUnsummon(m);
    }
};

// port 36701 npc_raging_spirit Northrend/IcecrownCitadel/boss_the_lich_king.cpp
/// 4.1589 npc_raging_spirit (ScriptedAI): rooted for 3 s after it appears, then it attacks; Soul Shriek at 12-15 s (12-15 s).
/// Deviations: the clone visual of its character (69198) is not shown; Soul Shriek 69242 (refused) is carried as 18850-21150 shadow
/// at every character in its 90° front cone within 15 yd, no silence.
struct PortRagingSpirit : LocalCreatureAI {
    enum : uint32_t { evUnroot=1, evSoulShriek=2 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        events.reset();setCombatMovement(false);
        events.schedule(evUnroot,3000);events.schedule(evSoulShriek,urand(12000,15000));
        doZoneInCombat();
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        if(!updateVictim())return;
        if(casting())return;
        switch(events.execute()) {
            case evUnroot:setCombatMovement(true);break;
            case evSoulShriek: {
                auto& m=me();
                for(auto* p:icc::instancePlayers(*this))if(icc3::inCone(m,p->x,p->y,15.f,float(M_PI)/4.f))icc::carriedDamage(*this,*p,69242,32,18850,21150);
                events.repeat(urand(12000,15000));
                break;
            }
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 36609 npc_valkyr_shadowguard Northrend/IcecrownCitadel/boss_the_lich_king.cpp
/// 4.1589 npc_valkyr_shadowguard (10-man normal): 2.5 s after it appears it grabs a random character on the platform that is not
/// the Lich King's victim and flies it to the nearest drop point at the platform's edge (the world triggers more than 5 yd below or
/// above the platform); reaching it, the character is dropped off the edge. Killing the Val'kyr frees the character.
/// Deviations: no seat (the character is put back at the Val'kyr while it is carried) - Val'kyr Carry 74445 / Harvest Soul 68985 are
/// not cast; the drop is the character killed (the fall below 700 the Lich King's check kills in AzerothCore); without a world
/// trigger in range the drop point is 58 yd from the platform's centre in the Val'kyr's direction; its flight is a point move at
/// the platform's height.
/// 4.1895 heroic (IsHeroic): damage below 50 % while carrying (DamageTaken) or reaching the drop point (after the drop) calls
/// GoSiphon - the character is let go (EJECT_ALL_PASSENGERS), the Val'kyr flies to 5-15 yd from the centre at 855-859 high and
/// from 2 s casts Life Siphon 73488 every 2.5 s at a random character on the platform that is not the Lich King's victim
/// (NonTankLKTargetSelector). The taunt target preference of EVENT_LIFE_SIPHON is not kept (no taunt aura on a creature here).
struct PortValkyrShadowguard : LocalCreatureAI {
    enum : uint32_t { evGrab=1, evLifeSiphon=2 };
    enum : uint32_t { kPointDrop=1, kPointSiphon=2, kLifeSiphon=73488 };
    uint64_t grabbed=0;
    bool carrying=false,siphoning=false,dropped=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();sightAggro=false;setReactState(0);setCombatMovement(false);siphoning=dropped=false;events.schedule(evGrab,2500);}
    void justDied(uint64_t) override {grabbed=0;carrying=false;}
    void goSiphon() {
        siphoning=true;grabbed=0;carrying=false;events.reset();
        auto& m=me();
        const float dist=float(urand(0,10000))/1000.f+5.f,angle=std::atan2(m.y-icc3lk::kCenter[1],m.x-icc3lk::kCenter[0]);
        movePoint(kPointSiphon,icc3lk::kCenter[0]+dist*std::cos(angle),icc3lk::kCenter[1]+dist*std::sin(angle),855.f+float(urand(0,4000))/1000.f);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        auto& m=me();
        if(isHeroic()&&!siphoning&&!dropped&&m.health>damage&&uint64_t(m.health-damage)*2u<uint64_t(m.maxHealth))goSiphon();
    }
    void dropPoint(float& x,float& y,float& z) {
        auto& m=me();
        float best=1e9f;bool found=false;
        for(auto* t:creaturesWithEntryInRange(icc3::kWorldTrigger,150.f)) {
            if(std::fabs(t->z-icc3lk::kPlatformZ)<=5.f)continue;
            const float d=distance2(t->x,t->y,t->z,m.x,m.y,m.z);
            if(d<best){best=d;x=t->x;y=t->y;z=t->z;found=true;}
        }
        if(found)return;
        const float a=std::atan2(m.y-icc3lk::kCenter[1],m.x-icc3lk::kCenter[0]);
        x=icc3lk::kCenter[0]+58.f*std::cos(a);y=icc3lk::kCenter[1]+58.f*std::sin(a);z=icc3lk::kPlatformZ;
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        if(id==kPointSiphon&&siphoning){events.schedule(evLifeSiphon,2000);return;} // POINT_START_SIPHON
        if(id!=kPointDrop||!carrying)return;
        if(auto* p=playerUnit(grabbed);p&&!p->dead)icc3::killPlayer(*this,*p,74445);
        grabbed=0;carrying=false;dropped=true;
        if(isHeroic())goSiphon(); // 4.1895 POINT_DROP_PLAYER: IsHeroic() ? GoSiphon() : DespawnOrUnsummon
        else despawnOrUnsummon(me());
    }
    void updateAI(uint32_t diff) override {
        auto& m=me();
        if(m.dead)return;
        events.update(diff);
        const uint32_t ev=events.execute();
        if(ev==evLifeSiphon) {
            uint64_t tank=0;if(auto* lk=icc2::first(*this,icc3::kLichKing))tank=lk->targetGuid;
            auto picks=icc2::randomPlayers(*this,1,[&](const LocalRealmPlayer& p){return p.guid!=tank&&icc3lk::onPlatform(p);});
            if(!picks.empty())castSpell(picks[0]->guid,kLifeSiphon);
            events.schedule(evLifeSiphon,2500);
            return;
        }
        if(siphoning)return;
        if(ev==evGrab) {
            uint64_t tank=0;if(auto* lk=icc2::first(*this,icc3::kLichKing))tank=lk->targetGuid;
            auto picks=icc2::randomPlayers(*this,1,[&](const LocalRealmPlayer& p){return p.guid!=tank&&icc3lk::onPlatform(p)&&!g.icc3Held(p.guid);});
            if(picks.empty()){events.schedule(evGrab,2000);return;}
            grabbed=picks[0]->guid;carrying=true;
            float x,y,z;dropPoint(x,y,z);
            nearTeleportTo(picks[0]->x,picks[0]->y,picks[0]->z,m.orientation);
            movePoint(kPointDrop,x,y,icc3lk::kPlatformZ);
        }
        if(!carrying)return;
        auto* p=playerUnit(grabbed);
        if(!p||p->dead) { // 4.1900 PassengerBoarded(apply false) before the drop: IsHeroic() ? GoSiphon() : DespawnOrUnsummon(1s)
            grabbed=0;carrying=false;
            if(!siphoning&&!dropped){if(isHeroic())goSiphon();else despawnOrUnsummon(me());} // (the 1 s delay not kept)
            return;
        }
        if(distance2(m.x,m.y,m.z,p->x,p->y,p->z)>1.f)g.uld5TeleportPlayer(*p,m.x,m.y,m.z,p->orientation);
    }
};

// port 37799 npc_icc_lk_checktarget Northrend/IcecrownCitadel/boss_the_lich_king.cpp
/// 4.1589 the Vile Spirit 37799 (npc_icc_lk_checktarget with the Lich King's VileSpiritActivateEvent): passive, wandering 10 yd for
/// 15 s, then it hunts a random character on the platform; within 5 yd of any character it bursts - Spirit Burst at every character
/// within 5 yd - and despawns.
/// Deviations: Spirit Burst 70503 (refused) is carried as its 18850-21150 shadow; the move and damage search spells 70501 / 70502
/// are the port's own target pick and distance check. The Drudge Ghouls (37695, the same script) are PortDrudgeGhoulIcc below.
struct PortVileSpirit : LocalCreatureAI {
    uint32_t activateMs=15000;
    uint64_t target=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);moveRandom(10.f);}
    void updateAI(uint32_t diff) override {
        auto& m=me();
        if(m.dead)return;
        if(activateMs){activateMs=activateMs>diff?activateMs-diff:0;if(activateMs)return;}
        for(auto* p:icc::instancePlayers(*this))
            if(distance2(m.x,m.y,m.z,p->x,p->y,p->z)<=25.f) {
                icc2::damageAround(*this,m.x,m.y,m.z,5.f,70503,32,18850,21150);
                if(auto* lk=icc2::first(*this,icc3::kLichKing))if(auto* ai=g.creatureAI(*lk))ai->setData(45814622u,1); // the summoner's SetData(DATA_VILE, 1)
                despawnOrUnsummon(m);
                return;
            }
        auto* p=playerUnit(target);
        if(!p||p->dead) {
            auto picks=icc2::randomPlayers(*this,1,[](const LocalRealmPlayer& c){return icc3lk::onPlatform(c);});
            if(picks.empty())return;
            target=picks[0]->guid;moveFollow(target,0.01f,0.f);
        }
    }
};

// port 37695 npc_icc_lk_checktarget Northrend/IcecrownCitadel/boss_the_lich_king.cpp
/// 4.1589 the Drudge Ghoul 37695 (npc_icc_lk_checktarget, ScriptedAI): melee; a victim that leaves the platform
/// (IsValidPlatformTarget) is dropped for another target, and with none left on the platform it evades.
/// Deviation: the target switch is a threat drop on the victim, not CanAIAttack's filter of the whole threat list.
struct PortDrudgeGhoulIcc : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void updateAI(uint32_t) override {
        if(!updateVictim())return;
        if(auto* v=playerUnit(victim());v&&!icc3lk::onPlatform(*v)) {
            reduceThreat(v->guid,threatOf(v->guid));
            bool any=false;for(auto* p:icc::instancePlayers(*this))if(icc3lk::onPlatform(*p)){any=true;break;}
            if(!any)enterEvadeModeOf(me());
            return;
        }
        doMeleeAttackIfReady();
    }
};

// port 36823 npc_terenas_menethil Northrend/IcecrownCitadel/boss_the_lich_king.cpp
/// 4.1899 npc_terenas_menethil in the normal Frostmourne room (36823, summoned for a harvested soul). ACTION_FROSTMOURNE_INTRO:
/// rooted, half health; his lines at 2 s (the root gone), 11 s and 25 s; Destroy Soul at 1 min. Light's Favor (his addon aura
/// 69382) is carried: 5000 health every second and his damage done raised by his health percent. He fights the Spirit Warden
/// (AttackStart at the summon; his swings are carried at it). A lethal blow leaves him at 1 health and, as Destroy Soul at
/// 1 min, ends the soul: the warden's Destroy Soul 74086 kills the character, Terenas Loses Inside, not selectable, passive,
/// gone 2 s later and the Lich King's ACTION_TELEPORT_BACK 1 s later. ACTION_TELEPORT_BACK (the warden dead): Restore Soul's
/// 2 s cast, then the Lich King's ACTION_TELEPORT_BACK; gone 3 s later. Deviation: his loss model 16946 is not shown.
struct PortTerenasFrostmourneNormal : LocalCreatureAI {
    enum : uint32_t { evTalk1=1,evTalk2,evTalk3,evDestroySoul,evTeleportBack,evRestored,evDespawn };
    static constexpr uint32_t kWarden=36824;
    bool lost=false; uint32_t favorMs=1000,swingMs=2000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);sightAggro=false;}
    LocalRealmNpc* lichKing(){return icc2::first(*this,icc3::kLichKing);}
    void doAction(int32_t action) override {
        if(action==PortTheLichKing::kActionFrostmourneIntro) {
            setCombatMovement(false);me().health=std::max<uint32_t>(1,me().maxHealth/2);
            events.reset();events.schedule(evTalk1,2000);events.schedule(evTalk2,11000);events.schedule(evTalk3,25000);events.schedule(evDestroySoul,60000);
        } else if(action==PortTheLichKing::kActionTeleportBack&&!lost) {
            events.reset();lost=true; // no more swings or loss: Restore Soul 72595's 2 s cast
            events.schedule(evRestored,2000);events.schedule(evDespawn,3000);
        }
    }
    void loseSoul() {
        if(lost)return;
        lost=true;events.reset();
        if(auto* w=findNearestCreature(kWarden,20.f))for(auto* p:icc::instancePlayers(*this))
            if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=40.f*40.f&&g.instakillLog(*p,w->guid,74086u,*w)) // P20 the warden's INSTAKILL log
                g.npcAuraDamage(*w,*p,74086,2,p->health,players(),false,false); /* Solo-Balance: a kill or a share of health, never scaled */ // Destroy Soul
        if(auto* w=findNearestCreature(kWarden,20.f))despawnOrUnsummon(*w);
        setUnitFlag(kLocalUnitFlagNotSelectable,true);setReactState(0);
        events.schedule(evTeleportBack,1000);events.schedule(evDespawn,2000);
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(damage<me().health)return;
        damage=me().health>1?me().health-1:0;
        loseSoul();
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evTalk1:setCombatMovement(true);talk(0);break;
                case evTalk2:talk(1);break;
                case evTalk3:talk(2);break;
                case evDestroySoul:loseSoul();break;
                case evTeleportBack:case evRestored:if(auto* lk=lichKing())doActionOf(*lk,PortTheLichKing::kActionTeleportBack);break;
                case evDespawn:despawnOrUnsummon(me());return;
                default:break;
            }
        }
        if(lost)return;
        auto& m=me();
        if(favorMs>diff)favorMs-=diff;else{favorMs=1000;m.health=std::min<uint32_t>(m.maxHealth,m.health+5000);} // Light's Favor
        auto* w=findNearestCreature(kWarden,20.f);
        if(!w)return;
        if(swingMs>diff){swingMs-=diff;return;}
        swingMs=2000;
        if(const auto* def=g.content->npc(m.entry)) {
            const uint32_t pct=uint32_t(uint64_t(m.health)*100u/std::max<uint32_t>(1,m.maxHealth));
            const uint32_t raw=uint32_t(std::min<uint64_t>(uint64_t(g.npcMeleeDamage(m,g.npcWeaponRoll(m,*def)))*(100u+pct)/100u,1000000u));
            g.damageNpcByNpc(*w,m,raw,LocalMeleeOutcome::Hit,players());
        }
    }
};

// port 36824 npc_spirit_warden Northrend/IcecrownCitadel/boss_the_lich_king.cpp
/// 4.1899 npc_spirit_warden (36824, summoned with Terenas for a harvested soul): it fights Terenas (AddThreat 300000 - its
/// swings and Soul Rip are carried at him, not at the character); Soul Rip 69397 at 12-15 s (23-27 s): for its 8 s channel
/// 5000 x the tick shadow at Terenas every second (spell_the_lich_king_soul_rip_aura); Dark Hunger (its addon aura 69383)
/// heals it by half of the damage it deals. Its death: Terenas' ACTION_TELEPORT_BACK.
struct PortSpiritWarden : LocalCreatureAI {
    uint32_t soulRipMs=0,ripTicks=0,ripTickMs=0,swingMs=2000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {soulRipMs=urand(12000,15000);ripTicks=0;setReactState(0);sightAggro=false;}
    LocalRealmNpc* terenas(){return findNearestCreature(36823,20.f);}
    void justDied(uint64_t) override {if(auto* t=terenas())doActionOf(*t,PortTheLichKing::kActionTeleportBack);}
    void strike(LocalRealmNpc& t,uint32_t raw,uint32_t spell,uint32_t school) {
        const uint32_t before=t.health;
        g.damageNpcByNpc(t,me(),raw,LocalMeleeOutcome::Hit,players(),spell,school);
        const uint32_t dealt=before>t.health?before-t.health:0;
        me().health=std::min<uint32_t>(me().maxHealth,me().health+dealt/2); // Dark Hunger
    }
    void updateAI(uint32_t diff) override {
        auto* t=terenas();
        if(!t||t->dead)return;
        if(ripTicks) {
            if(ripTickMs>diff)ripTickMs-=diff;
            else{ripTickMs=1000;const uint32_t tick=9u-ripTicks;--ripTicks;strike(*t,5000u*tick,69398,32);}
            return; // channelling
        }
        if(soulRipMs>diff)soulRipMs-=diff;
        else{soulRipMs=urand(23000,27000);ripTicks=8;ripTickMs=1000;return;}
        if(swingMs>diff){swingMs-=diff;return;}
        swingMs=2000;
        if(const auto* def=g.content->npc(me().entry))strike(*t,g.npcMeleeDamage(me(),g.npcWeaponRoll(me(),*def)),0,1);
    }
};

// port 39217 npc_terenas_menethil Northrend/IcecrownCitadel/boss_the_lich_king.cpp
/// 4.1899 npc_terenas_menethil in the heroic Frostmourne room (39217): he stands; his two lines and Restore Souls are timed by
/// PortTheLichKing (EVENT_FROSTMOURNE_HEROIC), which summons him. 4.1900 DamageTaken: a lethal blow leaves him at 1 health and,
/// in heroic, nothing more (the normal room's loss is npc 36823's, PortTerenasFrostmourneNormal).
struct PortTerenasFrostmourne : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);setCombatMovement(false);}
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(damage<me().health)return;
        damage=me().health>1?me().health-1:0;
        if(isHeroic())return; // IsHeroic(): no Destroy Soul, no teleport back
    }
    void updateAI(uint32_t) override {}
};

// port 37503 npc_icc_gauntlet_controller Northrend/IcecrownCitadel/icecrown_citadel.cpp
/// P16 Sindragosa's Ward, the Frostwing Hall gauntlet (icecrown_citadel.cpp:4066-4239, a NullCreatureAI). Reset: its summons
/// despawn and, unless DATA_SINDRAGOSA_GAUNTLET (13) is DONE, NOT_STARTED and the eight Nerub'ar on the walls (SummonSpiders).
/// ACTION_START_GAUNTLET (at_icc_gauntlet_event, areatrigger 5623, while 13 is NOT_STARTED): its line, IN_PROGRESS, the fight
/// check every second (no living character within 100 yd: EnterEvadeMode, i.e. Reset) and phase 1 - 30 Nerub'ar Broodlings
/// 10 s + 0.35 s each apart (18-39 yd away at z 250, down to 213.03 with Web Beam 69986) and the wall spiders down to 213.03.
/// Each summon's death but a broodling's, once only broodlings remain: phase 2 (broodlings, three Frostwarden pairs), phase 3
/// (broodlings, the spiders again, down), then KillSelf - JustDied sets 13 DONE (the Sindragosa entrance door's passage rule).
/// Deviations: flight is point moves (no gravity flags, no MoveLand animation); setActive is not kept.
struct PortIccGauntletController : LocalCreatureAI {
    enum : uint32_t { kBroodling=37232, kSorceress=37229, kWarrior=37228, kChampion=37501, kWebweaver=37502, kWebBeam=69986,
        kState=13, kPointEnterCombat=1, evCheckFight=1, evPhase1=2, evPhase2=3, evPhase3=4, evSummonBroodling=5 };
    std::vector<uint64_t> summons;
    using LocalCreatureAI::LocalCreatureAI;
    float frand(float lo,float hi){return lo+(hi-lo)*float(urand(0,10000))/10000.f;}
    void scheduleBroodlings(){for(uint32_t i=0;i<30;++i)events.schedule(evSummonBroodling,10000+i*350);}
    void summonBroodling() {
        const float dist=frand(18.f,39.f),o=frand(0.f,1.f)*2.f*float(M_PI);
        float ori=o-float(M_PI);while(ori<0.f)ori+=2.f*float(M_PI); // Position::NormalizeOrientation
        if(auto* b=summon(kBroodling,me().x+std::cos(o)*dist,me().y+std::sin(o)*dist,250.f,ori,kLocalSummonManual,0)) {
            const uint64_t id=b->guid;
            if(spellRuns(kWebBeam))if(auto* m=g.npc(id))castSpellBy(*m,id,kWebBeam);
            if(auto* m=g.npc(id))g.npcMovePoint(*m,kPointEnterCombat,m->x,m->y,213.03f);
        }
    }
    void summonFrostwardens() {
        for(uint32_t i=0;i<3;++i) {
            summon(i==1?kSorceress:kWarrior,4173.94f+i*7.f,2409.15f,211.033f,1.56f,kLocalSummonManual,0);
            summon(i==1?kSorceress:kWarrior,4173.94f+i*7.f,2556.71f,211.033f,4.712f,kLocalSummonManual,0);
        }
    }
    void summonSpiders() {
        static constexpr float kAt[8][4]={{4207.30f,2532.00f,256.0f,4.253f},{4228.79f,2510.36f,256.0f,3.577f},{4228.34f,2458.20f,256.0f,2.642f},
            {4207.54f,2437.18f,256.0f,2.073f},{4156.20f,2436.80f,256.0f,1.083f},{4133.50f,2459.28f,256.0f,0.483f},
            {4134.28f,2509.71f,256.0f,5.788f},{4156.29f,2532.19f,256.0f,5.187f}};
        for(uint32_t i=0;i<8;++i)summon(i%2?kWebweaver:kChampion,kAt[i][0],kAt[i][1],kAt[i][2],kAt[i][3],kLocalSummonManual,0);
    }
    void spidersMoveDown() {
        for(const uint64_t id:summons)if(auto* s=g.npc(id);s&&!s->dead&&!s->npcUnsummoned&&s->z>220.f) {
            if(spellRuns(kWebBeam))castSpellBy(*s,id,kWebBeam);
            if(auto* m=g.npc(id))g.npcMovePoint(*m,kPointEnterCombat,m->x,m->y,213.03f); // MoveLand
        }
    }
    void despawnAll() {
        const auto list=summons;summons.clear();
        for(const auto id:list)if(auto* m=g.npc(id);m&&m->npcSummonType&&!m->npcUnsummoned)g.npcUnsummon(*m,players());
    }
    void doAction(int32_t action) override {
        if(action!=2)return; // ACTION_START_GAUNTLET
        talk(0); // SAY_INIT
        events.reset();events.setPhase(0);
        events.schedule(evCheckFight,1000);
        events.schedule(evPhase1,0);
        setBossState(kState,kLocalBossInProgress);
    }
    void reset() override {
        events.reset();
        despawnAll();
        if(bossState(kState)!=kLocalBossDone){setBossState(kState,kLocalBossNotStarted);summonSpiders();}
    }
    void enterEvadeMode() override {reset();}
    void justDied(uint64_t) override {setBossState(kState,kLocalBossDone);}
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(summons,s.guid);}
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        std::erase(summons,s.guid);
        if(s.entry==kBroodling)return;
        const size_t broodlings=std::count_if(summons.begin(),summons.end(),[&](uint64_t id){const auto* m=g.npc(id);return m&&m->entry==kBroodling;});
        if(broodlings!=summons.size())return;
        if(events.phaseMask()==0){events.setPhase(1);events.schedule(evPhase2,0);}
        else if(events.phaseMask()==1){events.setPhase(2);events.schedule(evPhase3,0);}
        else g.npcKillSelf(*self,players());
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        switch(events.execute()) {
            case evCheckFight:
                for(auto* p:players())
                    if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&distanceTo(p->guid)<=100.f) {
                        events.schedule(evCheckFight,1000);return;
                    }
                enterEvadeMode();
                return;
            case evPhase1:scheduleBroodlings();spidersMoveDown();break;
            case evPhase2:scheduleBroodlings();summonFrostwardens();break;
            case evPhase3:scheduleBroodlings();summonSpiders();spidersMoveDown();break;
            case evSummonBroodling:summonBroodling();break;
            default:break;
        }
    }
};
