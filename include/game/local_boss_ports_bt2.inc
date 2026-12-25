// Black Temple part 2 boss ports (AzerothCore 4e80596 scripts): High Warlord Naj'entus, Gurtogg Bloodboil, Teron
// Gorefiend, Shade of Akama with Akama, the Akama creature generators, the Ashtongue Channelers and Sorcerers. Included by
// local_creature_ai.inc (Impl scope). The instance's doors and boss states come from the generated instance tables
// (instance_black_temple's door and boss data, local_instance_doors_generated.inc / local_instance_bosses_generated.inc).

static constexpr uint32_t kLocalNajentus=22887,kLocalNajentusSpine=185584;
static constexpr uint32_t kLocalShadeOfAkama=22841,kLocalAkamaShade=23191,kLocalAkamaGenerator=23210,kLocalAshtongueChanneler=23421,
    kLocalAshtongueSorcerer=23215,kLocalAshtongueDefender=23216,kLocalAshtongueElemental=23523,kLocalAshtongueRogue=23318,
    kLocalAshtongueSpiritbind=23524,kLocalAshtongueBroken=23319;

/// 4.1528 the living creatures of an entry within a radius of a creature (GetCreatureListWithEntryInGrid).
std::vector<LocalRealmNpc*> bt2CreaturesNear(const LocalRealmNpc& around,uint32_t entry,float radius) {
    std::vector<LocalRealmNpc*> out;
    for(auto& m:npcs)if(m.entry==entry&&m.mapId==around.mapId&&m.instanceId==around.instanceId&&!m.dead&&!m.npcUnsummoned&&
                         distance2(m.x,m.y,m.z,around.x,around.y,around.z)<=radius*radius)out.push_back(&m);
    return out;
}
LocalRealmNpc* bt2Instance(uint32_t mapId,uint32_t instanceId,uint32_t entry) {
    for(auto& m:npcs)if(m.entry==entry&&m.mapId==mapId&&m.instanceId==instanceId&&!m.npcUnsummoned)return &m;
    return nullptr;
}

// ---------------------------------------------------------------- 4.1528 Black Temple: High Warlord Naj'entus

// port 22887 boss_najentus Outland/BlackTemple/boss_warlord_najentus.cpp
/// 4.1528 boss_najentus (BossAI, DATA_HIGH_WARLORD_NAJENTUS). Engaged: his aggro line; Berserk 26662 with his enrage line
/// after 8 minutes; his special line every 25-100 s; Needle Spine every 15 s from 10 s (CastCustomSpell, MaxAffectedTargets 3:
/// spell_najentus_needle_spine's DUMMY hit - each of three enemies takes Needle Spine 39835); Impaling Spine every 20 s from
/// 21 s at a random enemy that is not the tank, the target's Summon Impaling Spine (39929: Naj'entus Spine 185584 at its feet)
/// and his needle line; Tidal Shield every minute, delaying his other abilities by 10 s. Slay and death lines.
/// The spine (185584: a goober whose use spell 39956 creates the Naj'entus Spine item 32408; the item's Hurl Spine 39948 is
/// spell_najentus_hurl_spine - a hit on him while he holds Tidal Shield removes it and he casts Tidal Burst 39878 at himself)
/// is carried by Impl::najentusSpineUsed: a character using the spine with Naj'entus within 40 yd hurls it at once.
/// Deviations: Needle Spine (39992, spell_najentus_needle_spine) and its damage 39835 are refused - the port picks three random
/// enemies within 100 yd itself and deals 39835's 2890 physical damage through npcAuraDamage (no SCRIPT_EFFECT part); Summon
/// Impaling Spine (39929, a player's object summon) is the port's summon of 185584 at the target (60 s); the Naj'entus Spine
/// item 32408 and Remove Spines (40354, spell_najentus_remove_spines: DestroyItemCount on every player) are not carried - the
/// spine is hurled straight from the object, so no item is left to remove.
struct PortNajentus : LocalBossAI {
    enum : uint32_t { kNeedleSpineDamage=39835, kNeedleDamage=2890, kTidalBurst=39878, kTidalShield=39872, kImpalingSpine=39837,
                      kBerserk=26662 };
    enum : uint8_t { kSayAggro=0, kSayNeedle=1, kSaySlay=2, kSaySpecial=3, kSayEnrage=4, kSayDeath=5 };
    using LocalBossAI::LocalBossAI;
    void reset() override {LocalBossAI::reset();}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayAggro);
        scheduler.schedule(8u*60000u,[this](LocalTaskContext&){talk(kSayEnrage);doCastSelf(kBerserk,true);});
        scheduleTimedEvent(25000,100000,[this]{talk(kSaySpecial);},25000,100000);
        scheduleTimedEvent(10000,10000,[this]{
            // CastCustomSpell(SPELL_NEEDLE_SPINE, SPELLVALUE_MAX_TARGETS, 3): three enemies of the area take 39835.
            std::vector<LocalRealmPlayer*> list;
            for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&
                                     distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=100.f*100.f)list.push_back(p);
            for(size_t n=0;n<3&&!list.empty();++n) {
                const size_t k=urand(0,uint32_t(list.size()-1));
                g.npcAuraDamage(me(),*list[k],kNeedleSpineDamage,1,kNeedleDamage,players(),false);
                list.erase(list.begin()+long(k));
            }
        },15000);
        scheduleTimedEvent(21000,21000,[this]{
            if(const uint64_t t=selectTarget(Select::Random,0,0.f,false,false)) {
                doCast(t,kImpalingSpine);
                float x,y,z;
                if(unitPosition(t,x,y,z))summonGameObject(kLocalNajentusSpine,x,y,z,0.f,60000); // the target's 39929
                talk(kSayNeedle);
            }
        },20000);
        scheduleTimedEvent(60000,60000,[this]{doCastSelf(kTidalShield);scheduler.delayAll(10000);},60000);
    }
    /// spell_najentus_hurl_spine: the spine's hit while he holds Tidal Shield.
    void spineHurled() {
        if(!unitHasAura(guid,kTidalShield))return;
        removeAurasDueToSpell(kTidalShield);
        doCastSelf(kTidalBurst,true);
    }
    void killedUnit(uint64_t victim) override {talk(kSaySlay,victim);}
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);talk(kSayDeath);}
};
/// 4.1528 Impl::najentusSpineUsed (useTransientObject): the Naj'entus Spine object, see PortNajentus.
bool najentusSpineUsed(LocalRealmPlayer& p,const LocalTransientObject& o,const std::vector<LocalRealmPlayer*>& players,std::string& result) {
    result="Naj'entus Spine";
    LocalRealmNpc* boss=nullptr;
    for(auto& m:npcs)if(m.entry==kLocalNajentus&&m.mapId==o.mapId&&m.instanceId==o.instanceId&&!m.dead&&!m.npcUnsummoned){boss=&m;break;}
    if(!boss||distance2(p.x,p.y,p.z,boss->x,boss->y,boss->z)>40.f*40.f)return true;
    if(auto* ai=dynamic_cast<PortNajentus*>(bindAI(*boss,players)))ai->spineHurled();
    const uint64_t spine=o.guid;
    despawnObjects([&](const LocalTransientObject& t){return t.guid==spine;},players);
    LOG_INFO("[LOCAL_BOSS] Naj'entus spine player=",p.guid," spine=",spine);
    return true;
}

// ---------------------------------------------------------------- 4.1528 Black Temple: Gurtogg Bloodboil

// port 22948 boss_gurtogg_bloodboil Outland/BlackTemple/boss_bloodboil.cpp
/// 4.1528 boss_gurtogg_bloodboil (BossAI, DATA_GURTOGG_BLOODBOIL). Engaged: his aggro line, Acidic Wound on himself; Bloodboil
/// every 10 s from 10 s unless he has Fel Rage; Fel Acid Breath (40508, 40595 in Fel Rage) at his victim every 30 s from 38 s;
/// Eject (40486 / 40597) every 20 s from 14 s; Arcing Smash (40457 / 40599) every 15 s from 5 s; Bewildering Strike every 30 s
/// from 28 s (delayed 30 s by each Fel Rage); Fel Rage every 90 s from 60 s at a random character within 40 yd that is not
/// the tank: Acidic Wound off him, Fel Rage 40594 and Insignificance on himself, the target's Fel Rage size 46787, the taunt,
/// Fel Geyser at the target, Fel Geyser stun on himself, Charge at his victim 2 s later and Acidic Wound back 28 s later;
/// Berserk with his enrage line after 10 minutes. Slay and death lines; evade beyond 105 yd of home.
/// Deviations:
///  * Bloodboil (42005: spell_gurtogg_bloodboil keeps the five farthest of the area) is refused - the port picks the five
///    farthest characters of his threat list itself and keeps 42005's periodic damage per character: 600 physical every
///    second for 24 s, a stack per hit (refreshing), through npcAuraDamage; no aura in the character's list.
///  * Fel Rage's target auras 40604 (+30000 health, +15000 armor), 40616 (-50 % costs, +300 % damage done, +100 % healing
///    done) and 41625 (stun/fear immunity) are refused and not applied; the taunt 40603 (the target's cast of MOD_TAUNT at
///    him) is the port's threat: the target gets his whole top threat plus 1, taken back when Fel Rage ends 28 s later.
///  * Fel Geyser (40569: root on the target and summon 23254 at its spot; 40593 at the summon: 3238 fire within 18 yd and a
///    knockback) is refused - the port deals 40593's damage itself to each character within 18 yd of the target's spot (no
///    root, no knockback, no summon).
///  * Eject 40486 (spell_gurtogg_eject on its SCRIPT_EFFECT) is refused - the port deals its 1000 physical at the victim and
///    takes 20 % of the victim's threat itself; the knockback (KNOCK_BACK 250 / 75) is not carried. Eject 40597 (Fel Rage) is
///    cast as is.
struct PortGurtoggBloodboil : LocalBossAI {
    enum : uint32_t { kAcidicWound=40484, kFelAcidBreath1=40508, kFelAcidBreath2=40595, kArcingSmash1=40457, kArcingSmash2=40599,
                      kEject1=40486, kEject2=40597, kBewilderingStrike=40491, kBloodboil=42005, kBerserk=45078, kCharge=40602,
                      kFelGeyserStun=40591, kFelGeyserDamage=40593, kFelRageSelf=40594, kFelRageSize=46787, kInsignificance=40618 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSaySpecial=2, kSayEnrage=3, kSayDeath=4 };
    enum : uint8_t { kGroupDelay=1 };
    struct Boil { uint8_t stacks=0; uint32_t left=0,tick=1000; };
    std::unordered_map<uint64_t,Boil> boils;
    uint64_t taunter=0;
    using LocalBossAI::LocalBossAI;
    bool felRage() {return unitHasAura(guid,kFelRageSelf);}
    void reset() override {LocalBossAI::reset();boils.clear();taunter=0;}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayAggro);
        doCastSelf(kAcidicWound,true);
        scheduleTimedEvent(10000,10000,[this]{
            if(felRage())return;
            for(uint32_t k=0;k<5;++k)if(const uint64_t t=selectTarget(Select::MaxDistance,k,0.f,true)) { // the five farthest
                auto& b=boils[t];b.stacks=uint8_t(std::min<uint32_t>(b.stacks+1u,255u));b.left=24000;
            }
        },10000);
        scheduleTimedEvent(38000,38000,[this]{doCastVictim(felRage()?kFelAcidBreath2:kFelAcidBreath1);},30000);
        scheduleTimedEvent(14000,14000,[this]{
            if(felRage()){doCastVictim(kEject2);return;}
            // Eject 40486 (spell_gurtogg_eject): 1000 physical at the victim, a knockback, and -20 % of the victim's threat.
            if(auto* p=playerUnit(victim())){g.npcAuraDamage(me(),*p,kEject1,1,1000,players(),false);modifyThreatByPercent(p->guid,-20);}
        },20000);
        scheduleTimedEvent(5000,5000,[this]{doCastVictim(felRage()?kArcingSmash2:kArcingSmash1);},15000);
        scheduleTimedEvent(60000,60000,[this]{
            const uint64_t target=selectTarget(Select::Random,0,40.f,true,false);
            if(!target)return;
            removeAurasDueToSpell(kAcidicWound);
            doCastSelf(kFelRageSelf,true);
            doCast(target,kFelRageSize,true);
            uint64_t top=0;for(const auto& e:me().threat)top=std::max(top,e.amount);
            addThreat(target,top+1);taunter=target; // 40603's taunt
            float x,y,z;
            if(unitPosition(target,x,y,z))for(auto* p:players()) // 40569 / 40593 at the target's spot
                if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&distance2(p->x,p->y,p->z,x,y,z)<=18.f*18.f)
                    g.npcAuraDamage(me(),*p,kFelGeyserDamage,8,3238,players(),false);
            doCastSelf(kFelGeyserStun,true);
            doCastSelf(kInsignificance,true);
            scheduler.schedule(2000,[this](LocalTaskContext&){doCastVictim(kCharge);});
            scheduler.schedule(28000,[this](LocalTaskContext&){
                doCastSelf(kAcidicWound,true);
                if(taunter){reduceThreat(taunter,threatOf(taunter));taunter=0;}
            });
            scheduler.delayGroup(kGroupDelay,30000);
        },90000);
        scheduler.schedule(10u*60000u,[this](LocalTaskContext&){talk(kSayEnrage);doCastSelf(kBerserk,true);});
        scheduler.scheduleGroup(28000,kGroupDelay,[this](LocalTaskContext& c){doCastVictim(kBewilderingStrike);c.repeat(30000);});
    }
    void updateAI(uint32_t diff) override {
        for(auto it=boils.begin();it!=boils.end();) {
            auto& b=it->second;
            auto* p=playerUnit(it->first);
            if(!p||p->dead||!p->health||b.left==0){it=boils.erase(it);continue;}
            b.left=b.left>diff?b.left-diff:0;
            if(b.tick<=diff) { // 42005's PERIODIC_DAMAGE, 1000 ms
                b.tick+=1000-diff;
                g.npcAuraDamage(me(),*p,kBloodboil,1,600u*b.stacks,players(),false);
            } else b.tick-=diff;
            ++it;
        }
        if(engaged()&&distance2(me().x,me().y,me().z,me().homeX,me().homeY,me().z)>105.f*105.f){enterEvadeMode();return;}
        LocalBossAI::updateAI(diff);
    }
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);talk(kSayDeath);boils.clear();}
};

// ---------------------------------------------------------------- 4.1528 Black Temple: Teron Gorefiend

// port 22871 boss_teron_gorefiend Outland/BlackTemple/boss_teron_gorefiend.cpp
/// 4.1528 boss_teron_gorefiend (BossAI, DATA_TERON_GOREFIEND). Engaged: Incinerate at a random enemy every 20-50 s from 20-30
/// s (its line at 50 %); Summon Doom Blossom every 35 s from 5-10 s (its line at 50 %); Crushing Shadows every 10-26 s from
/// 17-22 s (its line at 20 %); Shadow of Death every 30-50 s from 10 s at a random character that is not the tank and holds
/// neither Shadow of Death nor the spirit immunity; Berserk after 10 minutes, again every 5 minutes. Slay and death lines; his
/// intro line once at SetData(0, 1).
/// Shadow of Death (40251: 55 s; spell_teron_gorefiend_shadow_of_death) at its removal during the encounter: the target's
/// Summon Spirit (40266, the Vengeful Spirit it possesses), the spirit immunity 40282, Spiritual Vengeance 40268 (60 s; its
/// removal kills the target, spell_teron_gorefiend_spiritual_vengeance) and the four Shadowy Constructs (40270 / 41948 / 41949
/// / 41950: 23111 around the target). Reset and death: Shadow of Death Remove (41999) on everyone.
/// Deviations: Shadow of Death, its removal and Spiritual Vengeance (40251 / 41999 / 40268, all spell scripts) are refused -
/// the port tracks each marked character itself: 55 s after the mark the four Shadowy Constructs come at the character (the
/// port's summons, 25 s) and 60 s later the character dies (npcAuraDamage of 1000000 shadow, unabsorbed). The possession of
/// the Vengeful Spirit (23109, CHARM of a player, with its own spell bar: Spirit Lance, Spirit Chains, Spirit Volley,
/// Spirit Strike) is not carried - a player cannot be charmed into a creature here; during the 60 s the character keeps its
/// own body (40268's pacify and silence are not applied either) and only the death at the end is kept. Crushing Shadows'
/// MaxAffectedTargets 5 (CastCustomSpell) is not carried: the spell hits as its own columns say.
struct PortTeronGorefiend : LocalBossAI {
    enum : uint32_t { kIncinerate=40239, kSummonDoomBlossom=40188, kCrushingShadows=40243, kBerserk=45078, kShadowyConstruct=23111 };
    enum : uint8_t { kSayIntro=0, kSayAggro=1, kSaySlay=2, kSayBlossom=3, kSayIncinerate=4, kSayCrushing=5, kSayDeath=6 };
    struct Mark { uint32_t untilSpirit=55000, untilDeath=0; };
    std::unordered_map<uint64_t,Mark> marks;
    bool intro=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {LocalBossAI::reset();marks.clear();} // 41999 on everyone
    void justEngagedWith(uint64_t who) override {
        scheduleTimedEvent(20000,30000,[this]{
            if(const uint64_t t=selectTarget(Select::Random,0)){if(urand(0,99)<50)talk(kSayIncinerate);castSpell(t,kIncinerate);}
        },20000,50000);
        scheduleTimedEvent(5000,10000,[this]{if(urand(0,99)<50)talk(kSayBlossom);doCastSelf(kSummonDoomBlossom);},35000);
        scheduleTimedEvent(17000,22000,[this]{if(urand(0,99)<20)talk(kSayCrushing);doCastSelf(kCrushingShadows);},10000,26000);
        scheduleTimedEvent(10000,10000,[this]{
            // ShadowOfDeathSelector: not the tank, neither marked nor a spirit already.
            std::vector<uint64_t> list;
            for(const auto& e:me().threat)if(e.guid&&e.guid!=victim()&&!marks.count(e.guid))
                if(auto* p=playerUnit(e.guid);p&&!p->dead&&p->health)list.push_back(e.guid);
            if(!list.empty())marks[list[urand(0,uint32_t(list.size()-1))]]=Mark{};
        },30000,50000);
        scheduleTimedEvent(10u*60000u,10u*60000u,[this]{doCastSelf(kBerserk);},5u*60000u);
        LocalBossAI::justEngagedWith(who);
    }
    void updateAI(uint32_t diff) override {
        for(auto it=marks.begin();it!=marks.end();) {
            auto* p=playerUnit(it->first);
            auto& m=it->second;
            if(!p||p->dead||!p->health){it=marks.erase(it);continue;}
            if(m.untilSpirit) {
                if(m.untilSpirit>diff){m.untilSpirit-=diff;++it;continue;}
                m.untilSpirit=0;m.untilDeath=60000; // Shadow of Death removed: 40266 / 40282 / 40268 / the constructs
                if(engaged())for(uint32_t k=0;k<4;++k) {
                    const float a=float(k)*1.5707963f;
                    if(auto* s=summon(kShadowyConstruct,p->x+3.f*std::cos(a),p->y+3.f*std::sin(a),p->z,p->orientation,kLocalSummonTimedOrDead,25000))
                        s->npcFactionOverride=me().npcFactionOverride;
                }
                ++it;continue;
            }
            if(m.untilDeath>diff){m.untilDeath-=diff;++it;continue;}
            g.npcAuraDamage(me(),*p,40268,32,1000000,players(),true,false); /* Solo-Balance: a kill or a share of health, never scaled */ // Spiritual Vengeance's removal: Unit::Kill
            it=marks.erase(it);
        }
        LocalBossAI::updateAI(diff);
    }
    void setData(uint32_t type,uint32_t id) override {
        if(type||me().dead)return;
        if(id==1&&!intro){intro=true;talk(kSayIntro);}
    }
    void killedUnit(uint64_t victim) override {talk(kSaySlay,victim);}
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);talk(kSayDeath);marks.clear();}
};

// ---------------------------------------------------------------- 4.1528 Black Temple: Shade of Akama

// port 22841 boss_shade_of_akama Outland/BlackTemple/boss_shade_of_akama.cpp
/// 4.1528 boss_shade_of_akama (BossAI, DATA_SHADE_OF_AKAMA). Reset: not selectable, walking, defensive. Akama's Soul Channel
/// (40447) on him starts the event: IN_PROGRESS, the Ashtongue Channelers within 40 yd become selectable, the Creature
/// Generators within 100 yd start; every 1.2 s, while his walk speed is above 0 (Shade Soul Channel's stacks, -30 % each, from
/// the channelers and the arrived sorcerers), he walks to the engage point. There he becomes selectable, Akama's channel
/// ends, the generators stop, Akama turns aggressive with 900000 threat on him (Threat 41602) and Fixate, he attacks Akama and
/// adds 900000 threat on Akama every 3.5 s. Evade: the generators despawn all, the channelers turn unselectable. Death: the
/// generators despawn all, Akama's outro.
/// Deviations: Akama's channel hit (SpellHit of 40447 - a creature's spell hit on a creature is not reported) is Akama's
/// call of startEvent at his arrival; Shade Soul Channel (40401, spell_shade_of_akama_shade_soul_channel, and its stacking
/// 40520) is refused - the stacks are counted from the living channelers and the sorcerers that reached him, and he walks
/// at his own speed once fewer than four remain (speed 100 - 30 x stacks % > 0), not slowed per stack; Threat 41602 is the
/// port's addThreat; Shade of Akama Trigger (40955) at his death is not cast.
struct PortShadeOfAkama : LocalBossAI {
    enum : uint32_t { kFixate=40607 };
    static constexpr float kEngage[3]={512.48773f,400.8283f,112.77704f};
    std::vector<uint64_t> channelers,generators,sorcerers;
    bool started=false,arrived=false,walking=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        channelers.clear();generators.clear();sorcerers.clear();started=arrived=walking=false;
        setUnitFlag(kLocalUnitFlagNotSelectable,true);
        setReactState(1); // REACT_DEFENSIVE
        LocalBossAI::reset();
    }
    void doGenerators(int32_t action) {
        for(const uint64_t gg:generators)if(auto* m=creatureUnit(gg))if(auto* ai=g.bindAI(*m,players()))ai->doAction(action);
    }
    void enterEvadeMode() override {
        doGenerators(3); // ACTION_GENERATOR_DESPAWN_ALL
        for(const uint64_t c:channelers)if(auto* m=creatureUnit(c))g.npcSetUnitFlags(*m,kLocalUnitFlagNotSelectable,true);
        LocalBossAI::enterEvadeMode();
    }
    /// SpellHit of Akama's Soul Channel 40447.
    void startEvent() {
        if(started||me().dead)return;
        started=true;
        if(const auto* b=instanceBoss())setBossState(b->bossId,kLocalBossInProgress);
        for(auto* c:g.bt2CreaturesNear(me(),kLocalAshtongueChanneler,40.f)){channelers.push_back(c->guid);g.npcSetUnitFlags(*c,kLocalUnitFlagNotSelectable,false);}
        for(auto* gen:g.bt2CreaturesNear(me(),kLocalAkamaGenerator,100.f)) {
            generators.push_back(gen->guid);
            if(auto* ai=g.bindAI(*gen,players()))ai->doAction(1); // ACTION_GENERATOR_START
        }
        scheduler.schedule(1200,[this](LocalTaskContext& c){
            if(arrived)return;
            if(stacks()<4&&!walking){walking=true;movePoint(0,kEngage[0],kEngage[1],kEngage[2]);} // GetSpeed(MOVE_WALK) > 0.01
            c.repeat(1200);
        });
    }
    void sorcererArrived(uint64_t s){if(std::find(sorcerers.begin(),sorcerers.end(),s)==sorcerers.end())sorcerers.push_back(s);}
    uint32_t stacks() {
        uint32_t n=0;
        for(const uint64_t c:channelers)if(auto* m=creatureUnit(c);m&&!m->dead)++n;
        std::erase_if(sorcerers,[&](uint64_t s){auto* m=creatureUnit(s);return !m||m->dead;});
        return n+uint32_t(sorcerers.size());
    }
    void movementInform(uint32_t type,uint32_t point) override {
        if(type!=kLocalMotionPoint||point!=0||arrived)return; // POINT_MOTION_TYPE, POINT_ENGAGE
        arrived=true;
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
        scheduler.cancelAll();
        doGenerators(2); // ACTION_GENERATOR_STOP
        if(auto* akama=g.bt2Instance(me().mapId,me().instanceId,kLocalAkamaShade);akama&&!akama->dead) {
            akama->npcReactState=2; // REACT_AGGRESSIVE
            g.npcCancelChannelOrCast(*akama);
            addThreat(akama->guid,900000); // Threat 41602 and AddThreat
            if(auto* ai=g.bindAI(*akama,players()))ai->castSpell(guid,kFixate,true);
            if(auto* ai=g.bindAI(*akama,players()))ai->attackStart(*akama,guid);
            attackStart(me(),akama->guid);
        }
        scheduleTimedEvent(3500,3500,[this]{
            if(auto* akama=g.bt2Instance(me().mapId,me().instanceId,kLocalAkamaShade);akama&&!akama->dead)addThreat(akama->guid,900000);
        },3500);
    }
    void updateAI(uint32_t diff) override {scheduler.update(diff);if(updateVictim())doMeleeAttackIfReady();}
    void justDied(uint64_t killer) override {
        LocalBossAI::justDied(killer);
        doGenerators(3);
        if(auto* akama=g.bt2Instance(me().mapId,me().instanceId,kLocalAkamaShade))if(auto* ai=g.bindAI(*akama,players()))ai->doAction(1);
    }
};

// port 23191 npc_akama_shade Outland/BlackTemple/boss_shade_of_akama.cpp
/// 4.1528 npc_akama_shade. Reset (Shade of Akama not done): default faction, gossip, Stealth, walking. The gossip choice: no
/// gossip, Stealth off, he walks to the engage point - there his new home, the sparring faction and Akama's Soul Channel at
/// himself. In combat: Chain Lightning at his victim every 10-15 s from 2 s, Destructive Poison every 4-15 s from 5 s. Below
/// 20 % his low-health line once; a killing blow instead leaves him at 1 health: the generators despawn all, his death line,
/// the Shade evades and he goes. The outro (DoAction 1): he runs to the outro point; there Akama Soul Retrieve, at 15.6 s his
/// first line and the Ashtongue Broken (summon group 1, each walking 25 yd towards him), at 26.55 s and 37.5 s his lines, at 52
/// s the closest Broken's line, every Broken kneels, turns friendly and says its line 4.8 s later.
/// Deviations: Stealth 34189 and Akama Soul Retrieve 40902 are refused and not cast (Stealth's model is the creature's own);
/// he calls the Shade's startEvent at his arrival (the channel's SpellHit on the Shade is not reported).
struct PortAkamaShade : LocalCreatureAI {
    enum : uint32_t { kChainLightning=39945, kDestructivePoison=40874, kSoulChannel=40447 };
    enum : uint8_t { kSayBrokenFree0=0, kSayBrokenFree1=1, kSayBrokenFree2=2, kSayLowHealth=3, kSayDeath=4, kSayBrokenS1=0, kSayBrokenS2=1 };
    enum : uint32_t { kFactionDefault=1820, kFactionSparBuddy=1868 };
    static constexpr float kEngage[3]={517.4877f,400.79926f,112.77704f};
    static constexpr float kOutro[4]={469.0867f,401.0793f,118.52704f,0.087266460061073303f};
    bool sayLowHealth=false,died=false;
    using LocalCreatureAI::LocalCreatureAI;
    bool shadeDone(){const auto* b=me().instanceId?localInstanceBoss(me().mapId,kLocalShadeOfAkama):nullptr;return b&&bossState(b->bossId)==kLocalBossDone;}
    void reset() override {
        scheduler.cancelAll();
        if(shadeDone()){setNpcFlags(0);return;}
        setFaction(kFactionDefault);
        setNpcFlags(1); // UNIT_NPC_FLAG_GOSSIP
        sayLowHealth=died=false;
    }
    void gossipSelect(uint64_t /*player*/,uint32_t,uint32_t) override {
        setNpcFlags(0);
        movePoint(0,kEngage[0],kEngage[1],kEngage[2]);
    }
    void movementInform(uint32_t type,uint32_t point) override {
        if(type!=kLocalMotionPoint)return;
        if(point==0) {
            setHomeHere();
            setFaction(kFactionSparBuddy);
            doCastSelf(kSoulChannel,true);
            if(auto* s=g.bt2Instance(me().mapId,me().instanceId,kLocalShadeOfAkama))
                if(auto* ai=dynamic_cast<PortShadeOfAkama*>(g.bindAI(*s,players())))ai->startEvent();
        } else if(point==1) {
            scheduler.schedule(15600,[this](LocalTaskContext&){
                talk(kSayBrokenFree0);
                for(auto* b:summonCreatureGroup(1)) {
                    const float a=std::atan2(b->y-me().y,b->x-me().x);
                    g.npcMovePoint(*b,1,me().x+25.f*std::cos(a),me().y+25.f*std::sin(a),me().z);
                }
            });
            scheduler.schedule(26550,[this](LocalTaskContext&){talk(kSayBrokenFree1);});
            scheduler.schedule(37500,[this](LocalTaskContext&){talk(kSayBrokenFree2);});
            scheduler.schedule(52000,[this](LocalTaskContext&){
                auto brokens=g.bt2CreaturesNear(me(),kLocalAshtongueBroken,40.f);
                LocalRealmNpc* closest=nullptr;float best=1e9f;
                for(auto* b:brokens){const float d=distance2(b->x,b->y,b->z,me().x,me().y,me().z);if(d<best){best=d;closest=b;}}
                if(closest)talkBy(*closest,kSayBrokenS1);
                for(auto* b:brokens) {
                    b->npcFactionOverride=kFactionDefault;
                    const uint64_t bg=b->guid;
                    scheduler.schedule(4800,[this,bg](LocalTaskContext&){if(auto* m=creatureUnit(bg))talkBy(*m,kSayBrokenS2);});
                }
            });
        }
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(healthBelowPctDamaged(20,damage)&&!sayLowHealth){sayLowHealth=true;talk(kSayLowHealth);}
        else if(damage>=me().health&&!died) {
            died=true;
            for(auto* gen:g.bt2CreaturesNear(me(),kLocalAkamaGenerator,100.f))if(auto* ai=g.bindAI(*gen,players()))ai->doAction(3);
            damage=me().health?me().health-1:0;
            talk(kSayDeath);
            if(auto* s=g.bt2Instance(me().mapId,me().instanceId,kLocalShadeOfAkama))if(auto* ai=g.bindAI(*s,players()))ai->enterEvadeMode();
            despawnOrUnsummon(me());
        }
    }
    void doAction(int32_t action) override {if(action==1)movePoint(1,kOutro[0],kOutro[1],kOutro[2]);} // ACTION_AKAMA_START_OUTRO
    void enterEvadeMode() override {}
    void justEngagedWith(uint64_t) override {
        scheduleTimedEvent(2000,2000,[this]{doCastVictim(kChainLightning);},10000,15000);
        scheduleTimedEvent(5000,5000,[this]{doCastVictim(kDestructivePoison);},4000,15000);
    }
    void updateAI(uint32_t diff) override {scheduler.update(diff);if(updateVictim())doMeleeAttackIfReady();}
};

// port 23210 npc_creature_generator_akama Outland/BlackTemple/boss_shade_of_akama.cpp
/// 4.1528 npc_creature_generator_akama: started, a generator on the right side (y > 400) sends an Ashtongue wave every 50-60 s
/// from 10 s and a Defender every 30-40 s from 2-5 s; one on the left side a wave every 50-60 s from 3 s and a Sorcerer every
/// 30-35 s from 2-5 s, each while it has at most 20 living summons. A Sorcerer walks to 20 yd of the Shade; everything else
/// enters combat with the zone and attacks Akama. A summon's death frees its count (the corpse goes 10 s later). Stop cancels;
/// despawn-all unsummons everything.
/// Deviations: Ashtongue Wave B (42035: summons of the Elemental 23523, Rogue 23318 and Spiritbind 23524 at three spots around
/// the caster) is refused - the generator summons the three itself within 5 yd; the Sorcerer and Defender summons (40476 /
/// 40474) are the generator's own summons too, so the summon handling below runs for every one of them.
struct PortCreatureGeneratorAkama : LocalCreatureAI {
    std::vector<uint64_t> summons;
    uint32_t spawnCounter=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {scheduler.cancelAll();}
    void handleSummon(LocalRealmNpc* s) {
        if(!s)return;
        ++spawnCounter;summons.push_back(s->guid);
        auto* shade=g.bt2Instance(me().mapId,me().instanceId,kLocalShadeOfAkama);
        if(s->entry==kLocalAshtongueSorcerer) {
            if(shade){const float a=std::atan2(s->y-shade->y,s->x-shade->x);g.npcMovePoint(*s,0,shade->x+20.f*std::cos(a),shade->y+20.f*std::sin(a),shade->z);}
            return;
        }
        doZoneInCombat(s);
        if(auto* akama=g.bt2Instance(me().mapId,me().instanceId,kLocalAkamaShade);akama&&!akama->dead)attackStart(*s,akama->guid);
    }
    void summonOf(uint32_t entry_,float offset,float angle) {
        handleSummon(summon(entry_,me().x+offset*std::cos(angle),me().y+offset*std::sin(angle),me().z,me().orientation,kLocalSummonCorpseTimed,10000));
    }
    void wave() {for(uint32_t k=0;k<3;++k)summonOf(k==0?kLocalAshtongueElemental:k==1?kLocalAshtongueRogue:kLocalAshtongueSpiritbind,5.f,float(k)*2.0943951f);}
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        if(spawnCounter)--spawnCounter;
        std::erase(summons,s.guid);
    }
    void doAction(int32_t action) override {
        switch(action) {
            case 2:scheduler.cancelAll();break; // ACTION_GENERATOR_STOP
            case 1: { // ACTION_GENERATOR_START
                const bool right=me().y>400.f;
                scheduleTimedEvent(right?10000:3000,right?10000:3000,[this]{if(spawnCounter<=20)wave();},50000,60000);
                scheduleTimedEvent(2000,5000,[this,right]{
                    if(spawnCounter<=20)summonOf(right?kLocalAshtongueDefender:kLocalAshtongueSorcerer,0.f,0.f);
                },30000,right?40000u:35000u);
                break;
            }
            case 3: // ACTION_GENERATOR_DESPAWN_ALL
                for(const uint64_t sg:summons)if(auto* m=creatureUnit(sg))despawnOrUnsummon(*m);
                summons.clear();spawnCounter=0;scheduler.cancelAll();
                break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
};

// port 23215 npc_ashtongue_sorcerer Outland/BlackTemple/boss_shade_of_akama.cpp
/// 4.1528 npc_ashtongue_sorcerer (NullCreatureAI): at its point by the Shade it channels Shade Soul Channel at itself.
/// Deviation: 40401 is refused - its arrival counts as one of the Shade's channel stacks (PortShadeOfAkama::sorcererArrived).
struct PortAshtongueSorcerer : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void movementInform(uint32_t type,uint32_t point) override {
        if(type!=kLocalMotionPoint||point!=0)return;
        if(auto* s=g.bt2Instance(me().mapId,me().instanceId,kLocalShadeOfAkama))
            if(auto* ai=dynamic_cast<PortShadeOfAkama*>(g.bindAI(*s,players())))ai->sorcererArrived(guid);
    }
    void updateAI(uint32_t) override {}
};

// port 23421 npc_ashtongue_channeler Outland/BlackTemple/boss_shade_of_akama.cpp
/// 4.1528 npc_ashtongue_channeler (NullCreatureAI): every 3.6 s Shade Soul Channel at itself unless casting.
/// Deviation: 40401 is refused - a living channeler counts as one of the Shade's channel stacks (PortShadeOfAkama::stacks).
struct PortAshtongueChanneler : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void updateAI(uint32_t) override {}
};
