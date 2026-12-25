// boss ports, Ulduar part 3 (map 603): General Vezax with the Saronite Vapors and the Saronite Animus, and Thorim
// with Sif, the arena's mock fight, the arena waves, the gauntlet (the Iron Ring and Iron Honor Guards, the Dark Rune
// Acolytes, the Runic Colossus and the Ancient Rune Giant), the trap bunny and the lightning pillars. The encounter states
// and doors are the generated instance tables; the boss state of each is set by its port as boss_vezax / boss_thorim do.
//
// Not ported in this block: Mimiron (the three vehicles Leviathan Mk II 33432, VX-001 33651 and the Aerial Command Unit
// 33670 are vehicle templates with C++ scripts), Yogg-Saron (33288 is a vehicle template; Sara, the brain and the tentacles
// depend on it) and Algalon the Observer (summoned through the Celestial Planetarium console and Brann's intro, with the
// one-hour persistent timer). 4.1702 Thorim's Lightning Orb (33138) and Sif's Blizzard (32879) are summoned; their
// refused spells (Lightning Destruction 62393, Blizzard 62577) are carried by their ports (local_boss_ports_p16m.inc).

struct uld3 { // a struct: these helpers are members of LocalGameplay::Impl
static constexpr uint32_t kBossThorim=10,kBossVezax=11;
static constexpr uint32_t kTeleport=62940; // SPELL_TELEPORT (the keepers' leave)
/// ScriptedAI::SelectTargetFromPlayerList(maxdist): a random living character of the instance within the range.
static LocalRealmPlayer* randomPlayer(LocalCreatureAI& ai,float maxD,const std::function<bool(const LocalRealmPlayer&)>& ok={}) {
    std::vector<LocalRealmPlayer*> list;
    const auto& m=ai.me();
    for(auto* p:ai.players()) {
        if(!p||p->dead||!p->health||p->mapId!=m.mapId||p->instanceId!=m.instanceId)continue;
        if(distance2(m.x,m.y,m.z,p->x,p->y,p->z)>=maxD*maxD)continue;
        if(ok&&!ok(*p))continue;
        list.push_back(p);
    }
    return list.empty()?nullptr:list[ai.urand(0,uint32_t(list.size()-1))];
}
/// GameObject::SetGoState on the nearest object of the entry (InstanceScript::GetGameObject).
static void goState(LocalCreatureAI& ai,uint32_t entry,uint32_t state) {if(const auto* o=ai.findNearestGameObject(entry,400.f))ai.setGoState(o,state);}
};

// ---------------------------------------------------------------- 4.1559 Ulduar: General Vezax

// port 33271 boss_vezax Northrend/Ulduar/Ulduar/boss_general_vezax.cpp
/// 4.1559 boss_vezax (BossAI, BOSS_VEZAX). Engaged: his aggro line, Clear Demonic Circle (62037) on himself, Shadow Crash at
/// 13 s (10 s) at a random character farther than 3 yd (else any), his attack timer pushed back 2 s; Searing Flames (62661,
/// not while the Saronite Barrier holds) at his victim at 10 s (15 s, 8 s in 25-man); Surge of Darkness (62662, with his
/// line and emote) at 63 s (63 s, delaying the flames 10 s); Mark of the Faceless at 20 s (40 s) on a random character more
/// than 15 yd away when at least 4 (9 in 25-man) stand out there, else one within 15 yd; Saronite Vapors (63081, with the
/// emote) at 30 s (30 s). After the sixth vapors with no vapor killed (hard mode still available): the vapors become
/// unattackable and run to the room's centre, everything is delayed 12 s, 6 s later the first vapor's Saronite Animus
/// Formation (63319, with the animus emote), 2 s later his hard-mode line and barrier emote, Saronite Barrier (63364) on
/// himself and the first vapor's Summon Saronite Animus (63145), 2.5 s later the vapors despawn. Berserk (26662, with its
/// line) at 10 min or as soon as he leaves the room (x 1720-1940, y 20-210). The animus' death removes the barrier and
/// sets the hard-mode loot (DATA 1); a vapor's death makes hard mode unavailable. Slay line on characters, death line.
/// Deviations:
///  * Shadow Crash 62660 (a missile spell triggering 62659 and the ground aura 63277) is refused by the generator: the port
///    casts its impact Shadow Crash 62659 (the damage and knockback around the target) straight at the target, with no
///    flight time; the void zone 63277/65269 is not left. A character hit by 62659 still clears Shadowdodger (DATA 2).
///  * Mark of the Faceless 63276 (its periodic dummy spell_mark_of_the_faceless_periodic_aura and the leech 63278 with
///    spell_mark_of_the_faceless_drainhealth) is refused: the port carries it for its 10 s, ticking every second 5000 shadow
///    from every other character within 15 yd of the marked one, healing Vezax by what it took; no aura shows on the target.
///  * Aura of Despair 62692 (spell_aura_of_despair_aura: no mana regeneration, Corrupted Rage/Wisdom) is refused and not cast.
///  * The 25-man timings (Is25ManRaid) are the 10-man ones: the realm's instances are 10-man.
///  * The hard-mode loot mode is kept as the DATA 1 value; there is no loot mode on the local corpse.
struct PortVezax : LocalBossAI {
    enum : uint32_t { kBerserk=26662, kShadowCrashDmg=62659, kSearingFlames=62661, kSurgeOfDarkness=62662,
                      kMarkOfTheFaceless=63278, kClearDemonicCircle=62037, kSummonSaroniteVapors=63081,
                      kAnimusFormation=63319, kSummonSaroniteAnimus=63145, kSaroniteBarrier=63364, kSaroniteVapors=33488 };
    enum : uint32_t { kEventShadowCrash=1, kEventSearingFlames=2, kEventSurge=3, kEventMark=4, kEventVapors=5, kEventSwirl=6,
                      kEventAnimus=7, kEventDespawnVapors=8, kEventBerserk=10 };
    enum : int32_t { kActionVaporDied=1, kActionAnimusDied=2 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSaySurge=2, kSayDeath=3, kSayBerserk=4, kSayHardmode=5, kEmoteAnimus=6,
                     kEmoteBarrier=7, kEmoteSurge=8, kEmoteBarrierFade=9, kEmoteVapors=10 };
    uint8_t vaporsCount=0;bool hardmodeAvailable=true,berserk=false,shadowdodger=true,hardLoot=false;
    uint64_t markTarget=0;uint32_t markLeftMs=0,markTickMs=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {vaporsCount=0;hardmodeAvailable=true;berserk=false;shadowdodger=true;hardLoot=false;markTarget=0;markLeftMs=0;LocalBossAI::reset();}
    /// 4.1637 SetLootMode(1) at reset, SetLootMode(3) when the Saronite Barrier fades (the animus dead).
    uint32_t lootMode() override {return hardLoot?3u:1u;}
    void moveInLineOfSight(uint64_t) override {}
    uint32_t getData(uint32_t id) override {return id==1?(hardLoot?1u:0u):id==2?(shadowdodger?1u:0u):0u;}
    void doAction(int32_t action) override {
        if(action==kActionVaporDied)hardmodeAvailable=false;
        else if(action==kActionAnimusDied){talk(kEmoteBarrierFade);removeAurasDueToSpell(kSaroniteBarrier);hardLoot=true;}
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        events.reschedule(kEventShadowCrash,13000);
        events.reschedule(kEventSearingFlames,10000,1);
        events.reschedule(kEventSurge,63000);
        events.reschedule(kEventMark,20000);
        events.reschedule(kEventVapors,30000);
        events.reschedule(kEventBerserk,10*60*1000);
        talk(kSayAggro);
        doCastSelf(kClearDemonicCircle,true);
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSaySlay);}
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);talk(kSayDeath);}
    void spellHitTarget(uint64_t target,uint32_t spell) override {if(spell==kShadowCrashDmg&&playerUnit(target))shadowdodger=false;}
    std::vector<LocalRealmNpc*> vapors() {
        std::vector<LocalRealmNpc*> out;
        for(const auto id:summons)if(auto* m=g.npc(id);m&&m->entry==kSaroniteVapors&&!m->dead&&!m->npcUnsummoned)out.push_back(m);
        return out;
    }
    /// The mark's ticks (spell_mark_of_the_faceless_periodic_aura, amplitude 1000, duration 10 s).
    void preUpdate(uint32_t diff) override {
        LocalBossAI::preUpdate(diff);
        if(!markTarget)return;
        markLeftMs=markLeftMs>diff?markLeftMs-diff:0;
        if(markTickMs>diff)markTickMs-=diff;
        else {
            markTickMs+=1000-diff;
            if(markTickMs>1000)markTickMs=1000;
            if(auto* t=playerUnit(markTarget);t&&!t->dead&&t->mapId==me().mapId&&t->instanceId==me().instanceId) {
                uint64_t drained=0;
                for(auto* p:players()) {
                    if(!p||p==t||p->dead||!p->health||p->mapId!=t->mapId||p->instanceId!=t->instanceId)continue;
                    if(distance2(p->x,p->y,p->z,t->x,t->y,t->z)>15.f*15.f)continue;
                    const uint32_t before=p->health;
                    g.npcAuraDamage(me(),*p,kMarkOfTheFaceless,32,5000,players(),false);
                    drained+=before>p->health?before-p->health:0;
                }
                if(drained&&!me().dead)me().health=uint32_t(std::min<uint64_t>(me().maxHealth,uint64_t(me().health)+drained));
            }
        }
        if(!markLeftMs)markTarget=0;
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(!berserk&&(me().x<1720.f||me().x>1940.f||me().y<20.f||me().y>210.f))events.reschedule(kEventBerserk,1);
        LocalBossAI::updateAI(diff);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case kEventBerserk: berserk=true;doCastSelf(kBerserk,true);talk(kSayBerserk);break;
            case kEventShadowCrash: {
                events.repeat(10000);
                uint64_t t=selectTarget(Select::Random,0,-3.f,true,true);
                if(!t)t=selectTarget(Select::Random,0,0.f,true,true);
                if(t)castSpell(t,kShadowCrashDmg,true); // deviation: the impact, not the missile 62660
                break;
            }
            case kEventSearingFlames:
                if(!unitHasAura(me().guid,kSaroniteBarrier))doCastVictim(kSearingFlames);
                events.repeat(is25ManRaid()?8000:15000); // 4.1707 Is25ManRaid() ? 8s : 15s
                break;
            case kEventSurge:
                talk(kSaySurge);talk(kEmoteSurge);
                doCastSelf(kSurgeOfDarkness);
                events.repeat(63000);
                events.delayEvents(10000,1);
                break;
            case kEventMark: {
                std::vector<LocalRealmPlayer*> outside,inside;
                for(auto* p:players()) {
                    if(!p||p->dead||!p->health||p->mapId!=me().mapId||p->instanceId!=me().instanceId)continue;
                    (distance2(me().x,me().y,me().z,p->x,p->y,p->z)>15.f*15.f?outside:inside).push_back(p);
                }
                LocalRealmPlayer* t=nullptr;
                if(outside.size()>=(is25ManRaid()?9u:4u))t=outside[urand(0,uint32_t(outside.size()-1))]; // 4.1895 Is25ManRaid() ? 9 : 4
                else if(!inside.empty())t=inside[urand(0,uint32_t(inside.size()-1))];
                if(t){markTarget=t->guid;markLeftMs=10000;markTickMs=1000;} // deviation: the port carries 63276
                events.repeat(40000);
                break;
            }
            case kEventVapors:
                ++vaporsCount;
                doCastSelf(kSummonSaroniteVapors);
                talk(kEmoteVapors);
                if(vaporsCount<6||!hardmodeAvailable)events.repeat(30000);
                else {
                    for(auto* v:vapors())doActionOf(*v,10); // the vapors' MoveCharge to the centre, unattackable
                    events.delayEvents(12000,0);
                    events.delayEvents(12000,1);
                    events.schedule(kEventSwirl,6000);
                }
                break;
            case kEventSwirl:
                if(const auto list=vapors();!list.empty()) {
                    talk(kEmoteAnimus);
                    castSpellBy(*list.front(),list.front()->guid,kAnimusFormation,true);
                    events.schedule(kEventAnimus,2000);
                }
                break;
            case kEventAnimus:
                if(const auto list=vapors();!list.empty()) {
                    talk(kSayHardmode);talk(kEmoteBarrier);
                    doCastSelf(kSaroniteBarrier,true);
                    castSpellBy(*list.front(),list.front()->guid,kSummonSaroniteAnimus,true);
                    events.schedule(kEventDespawnVapors,2500);
                }
                break;
            case kEventDespawnVapors: for(auto* v:vapors())despawnOrUnsummon(*v);break;
            default: break;
        }
    }
};

// port 33488 npc_ulduar_saronite_vapors Northrend/Ulduar/Ulduar/boss_general_vezax.cpp
/// 4.1559 npc_ulduar_saronite_vapors (NullCreatureAI): wanders 4 yd around its spawn. Death: Vezax's action 1 (hard mode no
/// longer available). Vezax's gather (MoveCharge to 1852.78, 81.38, 342.461 with UNIT_FLAG_NON_ATTACKABLE) arrives as its
/// action 10.
/// Deviations: the death aura Saronite Vapors 63323 (its periodic 63322 with spell_saronite_vapors_dummy_aura and
/// spell_saronite_vapors_damage: the stacking mana gain and health loss) is refused by the generator and not cast.
struct PortSaroniteVapors : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {moveRandom(4.f);}
    void justDied(uint64_t) override {if(auto* v=instanceCreature(uld3::kBossVezax))doActionOf(*v,PortVezax::kActionVaporDied);}
    void doAction(int32_t action) override {
        if(action!=10)return;
        setUnitFlag(0x2u,true); // UNIT_FLAG_NON_ATTACKABLE
        movePoint(0,1852.78f,81.38f,342.461f);
    }
    void updateAI(uint32_t) override {}
};

// port 33524 npc_ulduar_saronite_animus Northrend/Ulduar/Ulduar/boss_general_vezax.cpp
/// 4.1559 npc_ulduar_saronite_animus (ScriptedAI): Profound Darkness (63420) on itself every 2 s while it has a victim.
/// Death: Vezax's action 2 (the barrier fades, hard-mode loot).
/// Deviation: the 3 s DespawnOrUnsummon after its death is the corpse's own despawn (the port's AI ends with the death).
struct PortSaroniteAnimus : LocalCreatureAI {
    enum : uint32_t { kProfoundDarkness=63420 };
    uint32_t timerMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void justDied(uint64_t) override {if(auto* v=instanceCreature(uld3::kBossVezax))doActionOf(*v,PortVezax::kActionAnimusDied);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        timerMs+=diff;
        if(timerMs>=2000){doCastSelf(kProfoundDarkness,true);timerMs-=2000;}
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1559 Ulduar: Thorim

// port 32865 boss_thorim Northrend/Ulduar/Ulduar/boss_thorim.cpp
/// 4.1559 boss_thorim (BossAI, BOSS_THORIM). Reset: the side of the first character found (Alliance or Horde mercenaries),
/// the arena's mock fight (the Jormungar Behemoth, three Captured Mercenary Soldiers, the Captain and the Dark Rune Acolyte)
/// and the gauntlet (four Iron Ring Guards, three Dark Rune Acolytes, two Iron Honor Guards, the Runic Colossus and the Ancient
/// Rune Giant) summoned, the lever locked, both colossus doors closed, the fence open. Engaged: rooted and pacified on his
/// balcony, Sheath of Lightning (62276). The sixth death of the mock fight's pack: the lever unlocked, the Iron Ring Guards
/// and the colossus attackable, his first line and the fence closed, 9 s later his second, 6.5 s later Sif; 20 s after the
/// sixth death the arena phase: Dark Rune Warbringers (15 s), Evokers (from 5 s, 20 s), 6-7 Commoners (from 7 s, 21 s) and
/// Champions (from 10 s, 25 s) brought into the arena at a random one of its 14 entrances, an arena check every 5 s (no
/// living character in the arena below 425 yd: his wipe line, the checks end) and the 5 min limit; Sif starts her Touch of
/// Dominion. The Ancient Rune Giant's death allows the hit: a character above 430 yd damaging him brings him down to the
/// arena's middle (his jump line, Sheath removed, the threat reset with 1000 on a character in the arena), the ring phase:
/// Unbalancing Strike (62130) at 8 s (20 s), the lightning charge at 12.5 s, Chain Lightning (62131) at a random target at
/// 13 s (15 s) and Berserk (26662, with its line) at 5 min. Reached before Sif's dominion ends: hard mode, Sif joins the
/// fight. A lethal hit: no damage, he becomes friendly and unattackable at full health, his death line, the fence opened,
/// the chest (194312, 194313 in hard mode) at the arena's south end, his credit (64985) and DONE; 2 s later the outro lines
/// (Sif's transform in hard mode), 14 s after the last one Teleport (62940) and he despawns. Slay line on characters.
/// Deviations:
///  * Stormhammer 62042 and Charge Orb 62016 (the arena phase's attacks) are refused by the generator and not cast.
///  * The lightning charge: Lightning Pillar 62976 at a random Thorim Event Bunny and its Lightning Orb Charger 62278 (whose
///    hit makes him cast) are refused; the port faces the bunny and casts Lightning Charge 62466 at it and the buff 62279 on
///    himself, then again every 10 s (the reschedule of his SpellHit).
///  * 4.1702 the 5 min limit and the empty arena summon the Lightning Orb (33138, SummonCreature at his position: see its
///    port, local_boss_ports_p16m.inc); Berserk (62560, refused) is not cast at the 5 min limit.
///  * Sif's Touch of Dominion 62507 is refused: hard mode is "reached while Sif's 150 s dominion is still running" (her
///    finish event tells him), where AzerothCore checks its trigger aura 62565 on him.
///  * The arena waves appear at the arena's edge (19-24 yd from the middle towards their entrance) instead of jumping
///    there; his own jump to the middle is a near teleport.
///  * 4.1567 the Lever (194264, go_thorim_lever, ulduarThorimLeverUsed) is usable (its spell lock 1845 opened by the instance
///    catalog for this entry): it works once he has unlocked it (the mock fight's sixth death, GetData 3) and opens the
///    arena's Dark Iron Portcullis (194560).
///  * The chest is summoned by him (the map's SummonGameObject) with no loot recipient; the 25-man chests are not used.
struct PortThorim : LocalBossAI {
    enum : uint32_t { kSheathOfLightning=62276, kChainLightning=62131, kUnbalancingStrike=62130, kBerserk=26662,
                      kLightningChargeDamage=62466, kLightningChargeBuff=62279, kCredit=64985,
                      kBehemoth=32882, kSoldierAlly=32885, kSoldierHorde=32883, kCaptainAlly=32908, kCaptainHorde=32907,
                      kAcolyteI=32886, kIronRingGuard=32874, kAcolyteG=33110, kIronHonorGuard=32875, kRunicColossus=32872,
                      kRuneGiant=32873, kWarbringer=32877, kEvoker=32878, kChampion=32876, kCommoner=32904, kSif=33196,
                      kPillar=32892, kLever=194264, kLeverGate=194560, kFence=194559, kFirstDoors=194557, kSecondDoors=194558,
                      kChest=194312, kLightningOrb=33138 /* 4.1702 */ };
    enum : uint32_t { kEventStartPhase1=1, kEventLightningOrb=4, kEventNotReachInTime=5, kEventSpawnWarbringer=6,
                      kEventSpawnEvoker=7, kEventSpawnCommoner=8, kEventSpawnChampion=9, kEventUnbalancingStrike=10,
                      kEventLightningCharge=11, kEventChainLightning=12, kEventBerserk=13, kEventAggro=14, kEventAggro2=15,
                      kEventOutro1=16, kEventOutro2=17, kEventOutro3=18, kEventOutro4=19, kEventSummonSif=100 };
    enum : uint8_t { kPhaseStart=1, kPhaseRing=2, kPhaseOutro=3 };
    enum : int32_t { kActionStartTrashDied=1, kActionAllowHit=2, kActionSifJoin=3, kActionSifStartDominion=5,
                     kActionSifTransform=6, kActionIronHonorDied=7, kActionDominionDone=21 };
    enum : uint8_t { kSayAggro1=0, kSayAggro2=1, kSaySpecial2=3, kSayJumpdown=5, kSaySlay=6, kSayBerserk=7, kSayWipe=8,
                     kSayDeath=9, kSayEndNormal1=10, kSayEndHard1=13 };
    static constexpr float kMiddle[4]={2134.68f,-263.13f,419.44f,4.712389f};
    static constexpr float kArenaNpcs[14][4]={{2178.5f,-300.2f,441.97f,2.5f},{2188.12f,-295.1f,443.75f,2.5f},{2180.9f,-286.8f,433.3f,2.49f},
        {2193.2f,-280.6f,443.14f,2.79f},{2191.8f,-270.2f,438.3f,3.0f},{2186.84f,-238.5f,439.7f,3.4f},{2166.3f,-213.0f,440.0f,4.1f},
        {2100.5f,-213.5f,441.66f,5.4f},{2091.0f,-231.26f,435.17f,5.5f},{2083.2f,-239.2f,438.77f,5.85f},{2081.54f,-253.27f,434.67f,6.19f},
        {2077.65f,-272.73f,439.12f,0.15f},{2084.36f,-282.12f,435.87f,0.24f},{2087.46f,-298.71f,440.5f,0.59f}};
    bool encounterFinished=false,hardMode=false,hitAllowed=false,isAlly=true,hitByLightning=false,leverUnlocked=false,
         dominionDone=false,disabled=false;
    uint8_t trashCounter=0;
    using LocalBossAI::LocalBossAI;
    void disableThorim(bool apply) {
        disabled=apply;
        setUnitFlag(kLocalUnitFlagDisableMove|kLocalUnitFlagPacified,apply);
        setCombatMovement(!apply);
        if(apply)stopMoving();
    }
    void summonAt(uint32_t entry_,float x,float y,float z,float o,bool corpseTimed) {
        summon(entry_,x,y,z,o,corpseTimed?kLocalSummonCorpseTimed:kLocalSummonManual,corpseTimed?5000:0);
    }
    void spawnAllNpcs() {
        const uint32_t soldier=isAlly?kSoldierAlly:kSoldierHorde,captain=isAlly?kCaptainAlly:kCaptainHorde;
        summonAt(kBehemoth,2146.611f,-266.653f,419.8175f,2.70526f,true);
        summonAt(soldier,2127.24f,-251.309f,419.793f,5.89921f,true);
        summonAt(soldier,2120.1f,-258.99f,419.764f,6.24828f,true);
        summonAt(soldier,2123.32f,-254.771f,419.789f,6.17846f,true);
        summonAt(captain,2131.31f,-259.182f,419.974f,5.91667f,true);
        summonAt(kAcolyteI,2129.09f,-277.142f,419.756f,1.22173f,true);
        summonAt(kIronRingGuard,2217.69f,-337.394f,412.177f,1.23918f,false);
        summonAt(kIronRingGuard,2218.38f,-297.505f,412.176f,1.02974f,false);
        summonAt(kIronRingGuard,2235.26f,-338.345f,412.134f,1.58979f,false);
        summonAt(kIronRingGuard,2235.07f,-297.985f,412.134f,1.61336f,false);
        summonAt(kAcolyteG,2198.29f,-436.92f,419.985f,0.261799f,false);
        summonAt(kAcolyteG,2227.58f,-308.303f,412.134f,1.59372f,false);
        summonAt(kAcolyteG,2227.47f,-345.375f,412.134f,1.56622f,false);
        summonAt(kIronHonorGuard,2198.05f,-428.769f,419.985f,6.05629f,false);
        summonAt(kIronHonorGuard,2220.31f,-436.22f,412.26f,1.06465f,false);
        summonAt(kRunicColossus,2227.5f,-396.179f,412.176f,1.79769f,false);
        summonAt(kRuneGiant,2134.57f,-440.318f,438.331f,0.226893f,false);
    }
    void closeDoors() {uld3::goState(*this,kLever,1);uld3::goState(*this,kFirstDoors,1);uld3::goState(*this,kSecondDoors,1);uld3::goState(*this,kFence,0);}
    void reset() override {
        encounterFinished=encounterFinished||bossState(uld3::kBossThorim)==kLocalBossDone;
        if(!encounterFinished)LocalBossAI::reset();
        trashCounter=0;isAlly=true;hitAllowed=false;hardMode=false;hitByLightning=false;leverUnlocked=false;dominionDone=false;
        if(auto* p=uld3::randomPlayer(*this,1000.f))isAlly=localPlayerAlliance(*p);
        spawnAllNpcs();
        closeDoors();
        disableThorim(false);
    }
    void enterEvadeMode() override {if(encounterFinished)return;disableThorim(false);LocalBossAI::enterEvadeMode();}
    uint32_t getData(uint32_t id) override {return id==1?(!hitByLightning?1u:0u):id==2?(hardMode?1u:0u):id==3?(leverUnlocked?1u:0u):0u;}
    void doAction(int32_t action) override {
        if(action==kActionStartTrashDied) {
            if(++trashCounter<6)return;
            leverUnlocked=true; // the lever's GameObjectFlags 48 removed (4.1567: its use opens the gate, ulduarThorimLeverUsed)
            for(const auto id:summons)if(auto* c=g.npc(id);c&&(c->entry==kIronRingGuard||c->entry==kRunicColossus))g.npcSetUnitFlags(*c,kLocalUnitFlagImmuneToPc,false);
            events.schedule(kEventAggro,0);
            events.setPhase(kPhaseStart);
            events.schedule(kEventStartPhase1,20000);
            trashCounter=0;
        }
        else if(action==kActionAllowHit)hitAllowed=true;
        else if(action==kActionDominionDone)dominionDone=true;
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        const uint32_t e=s.entry;
        if(e==kBehemoth||e==kSoldierAlly||e==kSoldierHorde||e==kCaptainAlly||e==kCaptainHorde||e==kAcolyteI)doAction(kActionStartTrashDied);
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSaySlay);}
    void justEngagedWith(uint64_t) override {
        if(!encounterFinished)setBossState(uld3::kBossThorim,kLocalBossInProgress);
        disableThorim(true);
        doCastSelf(kSheathOfLightning,true);
    }
    LocalRealmPlayer* arenaPlayer() {
        for(auto* p:players())
            if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&p->x>2085.f&&p->x<2185.f&&p->y<-214.f&&p->y>-305.f&&p->z<425.f)return p;
        return nullptr;
    }
    void sifAction(int32_t action) {for(const auto id:summons)if(auto* s=g.npc(id);s&&s->entry==kSif&&!s->dead&&!s->npcUnsummoned)doActionOf(*s,action);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(auto* who=playerUnit(attacker);who&&hitAllowed&&who->z>430.f) {
            hitAllowed=false;
            disableThorim(false);
            events.setPhase(kPhaseRing);
            events.schedule(kEventUnbalancingStrike,8000,0,kPhaseRing);
            events.schedule(kEventLightningCharge,12500,0,kPhaseRing);
            events.schedule(kEventChainLightning,13000,0,kPhaseRing);
            events.schedule(kEventBerserk,5*60*1000,0,kPhaseRing);
            nearTeleportTo(kMiddle[0],kMiddle[1],kMiddle[2],kMiddle[3]); // deviation: MoveJump
            removeAurasDueToSpell(kSheathOfLightning);
            talk(kSayJumpdown);
            if(!dominionDone){hardMode=true;sifAction(kActionSifJoin);}
            resetAllThreat();
            if(auto* p=arenaPlayer())addThreat(p->guid,1000);
            moveChase();
        }
        if(damage<me().health&&me().health>=2)return;
        damage=0;
        if(encounterFinished)return;
        encounterFinished=true;
        setUnitFlag(kLocalUnitFlagNonAttackable,true);setFaction(35); // FACTION_FRIENDLY
        me().health=me().maxHealth;
        setReactState(0);stopMoving();resetAllThreat();interruptNonMeleeSpells();removeAllAuras();
        events.reset();
        disableThorim(true);
        talk(kSayDeath);
        events.setPhase(kPhaseOutro);
        events.schedule(kEventOutro1,2000,0,kPhaseOutro);
        uld3::goState(*this,kFence,0);
        summonGameObject((is25ManRaid()?194314u:uint32_t(kChest))+(hardMode?1u:0u),2134.73f,-286.32f,419.51f,4.65f,0); // 4.1707 Is25ManRaid() ? GO_THORIM_CHEST_HERO : GO_THORIM_CHEST
        doCastSelf(kCredit,true);
        setBossState(uld3::kBossThorim,kLocalBossDone);
    }
    void spellHitTarget(uint64_t target,uint32_t spell) override {if(spell==kLightningChargeDamage&&playerUnit(target))hitByLightning=true;}
    void spawnArenaNpc(uint32_t entry_) {
        const auto& p=kArenaNpcs[urand(0,13)];
        const float a=std::atan2(p[1]-kMiddle[1],p[0]-kMiddle[0]),d=float(urand(19,24));
        summon(entry_,kMiddle[0]+d*std::cos(a),kMiddle[1]+d*std::sin(a),kMiddle[2],p[3],kLocalSummonCorpseTimed,5000);
    }
    void lightningCharge() {
        std::vector<LocalRealmNpc*> pillars=creaturesWithEntryInRange(kPillar,100.f);
        std::erase_if(pillars,[](const LocalRealmNpc* c){return !c||c->dead;});
        if(pillars.empty())return;
        auto* pillar=pillars[urand(0,uint32_t(pillars.size()-1))];
        setFacing(angleTo(pillar->guid));
        castSpell(pillar->guid,kLightningChargeDamage,true);
        doCastSelf(kLightningChargeBuff,true);
    }
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        if(!encounterFinished&&!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventAggro: talk(kSayAggro1);events.schedule(kEventAggro2,9000);uld3::goState(*this,kFence,1);break;
            case kEventAggro2: talk(kSayAggro2);events.schedule(kEventSummonSif,6500);break;
            case kEventSummonSif: summon(kSif,2148.3f,-297.845f,438.331f,2.688f,kLocalSummonManual,0);break;
            case kEventStartPhase1:
                events.schedule(kEventSpawnWarbringer,0,0,kPhaseStart);
                events.schedule(kEventSpawnEvoker,5000,0,kPhaseStart);
                events.schedule(kEventSpawnCommoner,7000,0,kPhaseStart);
                events.schedule(kEventSpawnChampion,10000,0,kPhaseStart);
                events.schedule(kEventLightningOrb,5000,0,kPhaseStart);
                events.schedule(kEventNotReachInTime,5*60*1000,0,kPhaseStart);
                sifAction(kActionSifStartDominion);
                break;
            case kEventLightningOrb:
                if(arenaPlayer()){events.repeat(5000);break;}
                talk(kSayWipe);
                summon(kLightningOrb,me().x,me().y,me().z,0.f,kLocalSummonManual,0); // 4.1702 SummonCreature(NPC_LIGHTNING_ORB)
                events.cancel(kEventNotReachInTime);
                break;
            case kEventNotReachInTime: // deviation: no Berserk 62560 (refused)
                events.cancel(kEventLightningOrb);
                summon(kLightningOrb,me().x,me().y,me().z,0.f,kLocalSummonManual,0); // 4.1702
                break;
            case kEventSpawnWarbringer: spawnArenaNpc(kWarbringer);events.repeat(15000);break;
            case kEventSpawnEvoker: spawnArenaNpc(kEvoker);events.repeat(20000);break;
            case kEventSpawnCommoner: {const uint32_t n=urand(6,7);for(uint32_t i=0;i<n;++i)spawnArenaNpc(kCommoner);events.repeat(21000);break;}
            case kEventSpawnChampion: spawnArenaNpc(kChampion);events.repeat(25000);break;
            case kEventUnbalancingStrike: doCastVictim(kUnbalancingStrike);events.repeat(20000);break;
            case kEventLightningCharge: lightningCharge();events.repeat(10000);break;
            case kEventChainLightning: if(const uint64_t t=selectTarget(Select::Random,0))castSpell(t,kChainLightning);events.repeat(15000);break;
            case kEventBerserk: doCastSelf(kBerserk,true);talk(kSayBerserk);break;
            case kEventOutro1:
                if(hardMode){talk(kSayEndHard1);events.schedule(kEventOutro2,5000,0,kPhaseOutro);sifAction(kActionSifTransform);}
                else{talk(kSayEndNormal1);events.schedule(kEventOutro2,9000,0,kPhaseOutro);}
                break;
            case kEventOutro2: talk(uint8_t(hardMode?kSayEndHard1+1:kSayEndNormal1+1));events.schedule(kEventOutro3,hardMode?12000:10000,0,kPhaseOutro);break;
            case kEventOutro3:
                talk(uint8_t(hardMode?kSayEndHard1+2:kSayEndNormal1+2));
                setBossState(uld3::kBossThorim,kLocalBossDone);
                events.schedule(kEventOutro4,14000,0,kPhaseOutro);
                break;
            case kEventOutro4: doCastSelf(uld3::kTeleport);despawnOrUnsummon(me());break;
            default: break;
        }
        if(!encounterFinished&&!disabled)doMeleeAttackIfReady();
    }
};

// port 33196 boss_thorim_sif Northrend/Ulduar/Ulduar/boss_thorim.cpp
/// 4.1559 boss_thorim_sif (ScriptedAI): passive, her aggro line when summoned. Start dominion: 150 s later her "missed"
/// line and she despawns 5 s after (Thorim's hard mode no longer reachable). Join the fight: 9 s later her "reached" line,
/// Frost Nova at 1 s (20 s: a near teleport to a random point of the arena, 2.5 s later Frost Nova 62605, then Frostbolts
/// 62601 at a random character within 70 yd between her other casts), Frostbolt Volley (62604) at 11 s (13 s); every event
/// delayed 5 s by the teleport. Transform: Sif's Transform (64778), she despawns 5 s later.
/// Deviations: Touch of Dominion 62507 at Thorim is refused by the generator and not cast (the 150 s timer runs alone and
/// tells Thorim when it ends). 4.1702 her Blizzard: the Thorim Controller (32879) summoned 15 s after she joins and every
/// 30 s, for 30 s (its Blizzard is carried by its port, local_boss_ports_p16m.inc). The despawns 5 s later are her own timers.
struct PortSif : LocalCreatureAI {
    enum : uint32_t { kFrostbolt=62601, kFrostboltVolley=62604, kFrostNova=62605, kSifTransform=64778 };
    enum : uint32_t { kEventJoinTalk=101, kEventFinishDominion=102, kEventVolley=103, kEventBlizzard=104, kEventNovaStart=105, kEventNovaCast=106 };
    enum : uint32_t { kSifBlizzard=32879 }; // 4.1702
    enum : uint8_t { kSayAggro=0, kSayMissed=1, kSayReached=2 };
    bool allowCast=false;uint32_t despawnMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();setReactState(0);allowCast=false;}
    void moveInLineOfSight(uint64_t) override {}
    void isSummonedBy(uint64_t) override {talk(kSayAggro);}
    void doAction(int32_t action) override {
        if(action==PortThorim::kActionSifStartDominion)events.schedule(kEventFinishDominion,150000);
        else if(action==PortThorim::kActionSifJoin){interruptNonMeleeSpells();events.schedule(kEventJoinTalk,9000);events.cancel(kEventFinishDominion);}
        else if(action==PortThorim::kActionSifTransform){doCastSelf(kSifTransform,true);despawnMs=5000;events.reset();allowCast=false;}
    }
    void updateAI(uint32_t diff) override {
        if(despawnMs){if(despawnMs>diff)despawnMs-=diff;else{despawnMs=0;despawnOrUnsummon(me());return;}}
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventFinishDominion:
                talk(kSayMissed);despawnMs=5000;
                if(auto* t=instanceCreature(uld3::kBossThorim))doActionOf(*t,PortThorim::kActionDominionDone);
                return;
            case kEventJoinTalk:
                talk(kSayReached);
                events.schedule(kEventNovaStart,1000);
                events.schedule(kEventVolley,11000);
                events.schedule(kEventBlizzard,15000); // 4.1702 EVENT_SIF_BLIZZARD
                return;
            case kEventBlizzard: // 4.1702 SummonCreature(NPC_SIF_BLIZZARD, ..., TEMPSUMMON_TIMED_DESPAWN, 30000)
                summon(kSifBlizzard,2108.7f,-280.04f,419.42f,0.f,kLocalSummonTimed,30000);
                events.repeat(30000);
                return;
            case kEventVolley: doCastSelf(kFrostboltVolley);events.repeat(13000);return;
            case kEventNovaStart: {
                const float x=2108.f+float(urand(0,42)),y=-238.f-float(urand(0,46));
                nearTeleportTo(x,y,420.02f,std::atan2(PortThorim::kMiddle[1]-y,PortThorim::kMiddle[0]-x));
                events.repeat(20000);
                events.delayEvents(5000);
                events.schedule(kEventNovaCast,2500);
                allowCast=false;
                return;
            }
            case kEventNovaCast: allowCast=true;doCastSelf(kFrostNova);return;
            default: break;
        }
        if(allowCast)if(auto* t=uld3::randomPlayer(*this,70.f)){castSpell(t->guid,kFrostbolt);stopMoving();}
    }
};

/// ScriptedAI's casters (the acolytes, the evoker): DoMeleeAttackIfReady only below 10% mana.
static bool uld3LowMana(const LocalRealmNpc& m) {return !m.npcMaxMana||uint64_t(m.npcMana)*100/m.npcMaxMana<10;}

// port 32882 boss_thorim_start_npcs Northrend/Ulduar/Ulduar/boss_thorim.cpp
// port 32883 boss_thorim_start_npcs Northrend/Ulduar/Ulduar/boss_thorim.cpp
// port 32885 boss_thorim_start_npcs Northrend/Ulduar/Ulduar/boss_thorim.cpp
// port 32886 boss_thorim_start_npcs Northrend/Ulduar/Ulduar/boss_thorim.cpp
// port 32907 boss_thorim_start_npcs Northrend/Ulduar/Ulduar/boss_thorim.cpp
// port 32908 boss_thorim_start_npcs Northrend/Ulduar/Ulduar/boss_thorim.cpp
/// 4.1559 boss_thorim_start_npcs (ScriptedAI): the arena's mock fight. Reset and home: the soldiers and the captain attack
/// the Jormungar Behemoth within 60 yd; the Dark Rune Acolyte is passive and tends the fight (Renew 61967 at the captain from
/// 8 s, every 23 s). A character's damage: Thorim in combat with the zone and attacking that character, and the whole pack
/// within 100 yd turning on it at once (the threat cleared, aggressive); before that, below 60% health back to full.
/// Engaged: the acolyte heals and smites (Greater Heal 62334 at 10 s - itself below 60%, else the friend missing most within
/// 60 yd - every 10 s; Holy Smite 62335 at a random target every 1.6 s from 5 s; Renew 62333 every 7 s from 7 s - Greater Heal
/// on itself below 75% without Renew, else the friend missing most), the soldiers Barbed Shot (62318, 9 s / 12 s), Wing
/// Clip (40652, 5 s / 5 s) and Shoot (16496 beyond 8 yd, every 3.7 s), the captain Devastate (62317, 9 s / 9 s), Heroic
/// Strike (62444, 5 s / 12 s) and Sunder Armor (57807, 8 s / 12 s), the behemoth Acid Breath (62315, 12 s / 12 s) and Sweep
/// (62316, 5 s / 15 s); CallForHelp. The acolyte melees only below 10% mana.
/// Deviations: the acolyte's role-play Greater Heal (61965) and Circle of Healing (61964) and the captain's serverside
/// Threat (34915) are refused by the generator and not cast; the soldiers' AttackStartNoMove is a plain attack. A pet's
/// damage does not count as a character's (GetOwnerGUID). Renew's 25-man id (GetSpellIdForDifficulty) is the 10-man one.
struct PortThorimStartNpc : LocalCreatureAI {
    enum : uint32_t { kGreaterHeal=62334, kHolySmite=62335, kRenew=62333, kRenewRp=61967, kBarbedShot=62318, kWingClip=40652,
                      kShoot=16496, kDevastate=62317, kHeroicStrike=62444, kSunderArmor=57807, kAcidBreath=62315, kSweep=62316 };
    enum : uint32_t { kEventAcolyteGh=20, kEventAcolyteHs=21, kEventAcolyteR=22, kEventAcolyteRpRenew=24, kEventSoldierBs=30,
                      kEventSoldierS=31, kEventSoldierWc=32, kEventCaptainD=40, kEventCaptainHc=41, kEventCaptainSa=42,
                      kEventBreath=50, kEventSweep=51 };
    bool isCaster=false,playerAttack=false;
    using LocalCreatureAI::LocalCreatureAI;
    bool soldier() const {return entry==PortThorim::kSoldierAlly||entry==PortThorim::kSoldierHorde;}
    bool captain() const {return entry==PortThorim::kCaptainAlly||entry==PortThorim::kCaptainHorde;}
    void reset() override {events.reset();isCaster=entry==PortThorim::kAcolyteI;playerAttack=false;startMockBattle();}
    void justReachedHome() override {startMockBattle();}
    void startMockBattle() {
        events.reset();
        if(entry==PortThorim::kAcolyteI){setReactState(0);events.schedule(kEventAcolyteRpRenew,8000);return;}
        if(entry==PortThorim::kBehemoth)return;
        if(auto* b=findNearestCreature(PortThorim::kBehemoth,60.f))attackStart(me(),b->guid);
    }
    void engagePlayers(uint64_t who) {
        if(playerAttack)return;
        playerAttack=true;
        setReactState(2);
        resetAllThreat();
        attackStart(me(),who);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(!playerAttack&&playerUnit(attacker)) {
            if(auto* t=instanceCreature(uld3::kBossThorim);t&&!t->dead&&!creatureEngaged(*t)){g.smartSetInCombatWithZone(*t,0.f,players());attackStart(*t,attacker);}
            for(const uint32_t e:{uint32_t(PortThorim::kBehemoth),uint32_t(PortThorim::kSoldierAlly),uint32_t(PortThorim::kSoldierHorde),
                                  uint32_t(PortThorim::kCaptainAlly),uint32_t(PortThorim::kCaptainHorde),uint32_t(PortThorim::kAcolyteI)})
                for(auto* c:creaturesWithEntryInRange(e,100.f))
                    if(c&&!c->dead&&c!=&me())if(auto* s=dynamic_cast<PortThorimStartNpc*>(g.ensureCreatureAI(*c,players()))){auto* saved=s->self;s->self=c;s->engagePlayers(attacker);s->self=saved;}
            engagePlayers(attacker);
        }
        if(!playerAttack&&healthBelowPct(60))me().health=me().maxHealth;
    }
    void justEngagedWith(uint64_t) override {
        if(entry==PortThorim::kAcolyteI){events.reset();events.schedule(kEventAcolyteGh,10000);events.schedule(kEventAcolyteHs,5000);events.schedule(kEventAcolyteR,7000);}
        else if(soldier()){events.schedule(kEventSoldierBs,9000);events.schedule(kEventSoldierWc,5000);events.schedule(kEventSoldierS,0);}
        else if(captain()){events.schedule(kEventCaptainD,9000);events.schedule(kEventCaptainHc,5000);events.schedule(kEventCaptainSa,8000);}
        else if(entry==PortThorim::kBehemoth){events.schedule(kEventBreath,12000);events.schedule(kEventSweep,5000);}
        callForHelp();
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim()) {
            if(isCaster&&!playerAttack) {
                events.update(diff);
                if(casting())return;
                if(events.execute()==kEventAcolyteRpRenew) {
                    LocalRealmNpc* c=findNearestCreature(PortThorim::kCaptainAlly,60.f);
                    if(!c)c=findNearestCreature(PortThorim::kCaptainHorde,60.f);
                    if(c)castSpell(c->guid,kRenewRp);
                    events.repeat(23000);
                }
            }
            return;
        }
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventAcolyteGh:
                if(healthBelowPct(60))doCastSelf(kGreaterHeal);
                else if(auto* t=doSelectLowestHpFriendly(60.f,20))castSpell(t->guid,kGreaterHeal);
                events.repeat(10000);
                break;
            case kEventAcolyteHs: if(const uint64_t t=selectTarget(Select::Random,0))castSpell(t,kHolySmite);events.repeat(1600);break;
            case kEventAcolyteR:
                if(healthBelowPct(75)&&!unitHasAura(me().guid,kRenew))doCastSelf(kGreaterHeal);
                else if(auto* t=doSelectLowestHpFriendly(60.f,10))castSpell(t->guid,kRenew);
                events.repeat(7000);
                break;
            case kEventSoldierBs: doCastVictim(kBarbedShot);events.repeat(12000);break;
            case kEventSoldierWc: doCastVictim(kWingClip);events.repeat(5000);break;
            case kEventSoldierS: if(victim()&&distanceTo(victim())>8.f)doCastVictim(kShoot);events.repeat(3700);break;
            case kEventCaptainD: doCastVictim(kDevastate);events.repeat(9000);break;
            case kEventCaptainHc: doCastVictim(kHeroicStrike);events.repeat(12000);break;
            case kEventCaptainSa: doCastVictim(kSunderArmor);events.repeat(12000);break;
            case kEventBreath: doCastVictim(kAcidBreath);events.repeat(12000);break;
            case kEventSweep: doCastVictim(kSweep);events.repeat(15000);break;
            default: break;
        }
        if(!isCaster||uld3LowMana(me()))doMeleeAttackIfReady();
    }
};

// port 32874 boss_thorim_gauntlet_npcs Northrend/Ulduar/Ulduar/boss_thorim.cpp
// port 32875 boss_thorim_gauntlet_npcs Northrend/Ulduar/Ulduar/boss_thorim.cpp
// port 33110 boss_thorim_gauntlet_npcs Northrend/Ulduar/Ulduar/boss_thorim.cpp
/// 4.1559 boss_thorim_gauntlet_npcs (ScriptedAI). Engaged: the Iron Ring Guard's Whirling Trip (64151, 5 s / 5 s); the
/// Dark Rune Acolyte's heals and smites as the arena's acolyte; the Iron Honor Guard's Cleave (42724, 6 s / 6 s), Hamstring
/// (48639, 9 s / 9 s) and Shield Smash (62332, 15 s / 15 s), and the Ancient Rune Giant within 200 yd told (its Iron Honor
/// Guards every 10 s from 20 s); CallForHelp. The acolyte melees only below 10% mana.
/// Deviations: the Iron Ring Guard's Impale (62331 with spell_thorim_trash_impale_aura) is refused by the generator and not
/// cast; CallForHelp's 25 yd is the runtime's own radius.
struct PortThorimGauntletNpc : LocalCreatureAI {
    enum : uint32_t { kWhirlingTrip=64151, kShieldSmash=62332, kCleave=42724, kHamstring=48639, kGreaterHeal=62334,
                      kHolySmite=62335, kRenew=62333 };
    enum : uint32_t { kEventWhirl=61, kEventAcolyteGh=20, kEventAcolyteHs=21, kEventAcolyteR=22, kEventCleave=90,
                      kEventHamstring=91, kEventShieldSmash=92 };
    bool isCaster=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();isCaster=entry==PortThorim::kAcolyteG;}
    void justEngagedWith(uint64_t) override {
        if(entry==PortThorim::kIronRingGuard)events.schedule(kEventWhirl,5000);
        else if(entry==PortThorim::kAcolyteG){events.schedule(kEventAcolyteGh,10000);events.schedule(kEventAcolyteHs,5000);events.schedule(kEventAcolyteR,7000);}
        else if(entry==PortThorim::kIronHonorGuard) {
            events.schedule(kEventCleave,6000);events.schedule(kEventHamstring,9000);events.schedule(kEventShieldSmash,15000);
            if(auto* giant=findNearestCreature(PortThorim::kRuneGiant,200.f))doActionOf(*giant,PortThorim::kActionIronHonorDied);
        }
        callForHelp();
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventWhirl: doCastVictim(kWhirlingTrip);events.repeat(5000);break;
            case kEventAcolyteGh:
                if(healthBelowPct(60))doCastSelf(kGreaterHeal);
                else if(auto* t=doSelectLowestHpFriendly(60.f,20))castSpell(t->guid,kGreaterHeal);
                events.repeat(10000);
                break;
            case kEventAcolyteHs: if(const uint64_t t=selectTarget(Select::Random,0))castSpell(t,kHolySmite);events.repeat(1600);break;
            case kEventAcolyteR:
                if(healthBelowPct(75)&&!unitHasAura(me().guid,kRenew))doCastSelf(kGreaterHeal);
                else if(auto* t=doSelectLowestHpFriendly(60.f,10))castSpell(t->guid,kRenew);
                events.repeat(7000);
                break;
            case kEventCleave: doCastVictim(kCleave);events.repeat(6000);break;
            case kEventHamstring: doCastVictim(kHamstring);events.repeat(9000);break;
            case kEventShieldSmash: doCastVictim(kShieldSmash);events.repeat(15000);break;
            default: break;
        }
        if(!isCaster||uld3LowMana(me()))doMeleeAttackIfReady();
    }
};

// port 32872 boss_thorim_runic_colossus Northrend/Ulduar/Ulduar/boss_thorim.cpp
/// 4.1559 boss_thorim_runic_colossus (ScriptedAI). Reset: its four hand bunnies (33140 at x 2221 / 2210, 33141 at 2235 /
/// 2246, y -385) and Runic Smash at once: out of combat every 11 s Runic Smash Left or Right (62057 / 62058) on itself, the
/// bunnies back to y -385, 1 s later the smash walks the hall: every 0.5 s the bunnies of that side move 16 yd on and cast
/// Runic Smash (62465) until past y -260. Engaged: the smashes end, Runic Barrier (62338, with its line) at 10 s (20 s),
/// Smash (62339) at its victim at 18 s (10 s), Charge (32323) at a random target at 15 s (15 s). Death: the first colossus
/// doors open, Thorim's line, and the Ancient Rune Giant within 200 yd attackable.
/// Deviations: the bunnies are moved by setting their position (Creature::SetPosition with StopMovingOnCurrentPos); the
/// smash's side comes from the cast itself rather than its SpellHit on the colossus. The old bunnies despawn at a reset.
struct PortRunicColossus : LocalCreatureAI {
    enum : uint32_t { kRunicBarrier=62338, kSmash=62339, kRunicSmashLeft=62057, kRunicSmashRight=62058, kRunicSmashDamage=62465,
                      kCharge=32323, kRightBunny=33140, kLeftBunny=33141 };
    enum : uint32_t { kEventRunicBarrier=70, kEventSmash=71, kEventRunicSmash=72, kEventRunicSmashTrigger=73, kEventCharge=74 };
    bool leftHand=false,checkTarget=false;float nextTriggerPos=0.f;
    uint64_t triggerLeft[2]={0,0},triggerRight[2]={0,0};
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        nextTriggerPos=0.f;leftHand=false;checkTarget=false;
        events.reset();
        events.schedule(kEventRunicSmash,0);
        for(const uint64_t id:{triggerLeft[0],triggerLeft[1],triggerRight[0],triggerRight[1]})if(auto* c=g.npc(id);c&&!c->npcUnsummoned)despawnOrUnsummon(*c);
        const float z=me().z;
        auto make=[&](uint32_t e,float x)->uint64_t{auto* c=summon(e,x,-385.f,z,0.f,kLocalSummonManual,0);return c?c->guid:0;};
        triggerRight[0]=make(kRightBunny,2221.f);triggerRight[1]=make(kRightBunny,2210.f);
        triggerLeft[0]=make(kLeftBunny,2235.f);triggerLeft[1]=make(kLeftBunny,2246.f);
    }
    void justDied(uint64_t) override {
        uld3::goState(*this,PortThorim::kFirstDoors,0);
        if(auto* t=instanceCreature(uld3::kBossThorim))talkOf(*t,PortThorim::kSaySpecial2);
        if(auto* giant=findNearestCreature(PortThorim::kRuneGiant,200.f))g.npcSetUnitFlags(*giant,kLocalUnitFlagImmuneToPc,false);
    }
    void justEngagedWith(uint64_t) override {
        events.cancel(kEventRunicSmash);
        events.schedule(kEventRunicBarrier,10000);
        events.schedule(kEventSmash,18000);
        events.schedule(kEventCharge,15000);
        interruptNonMeleeSpells();
        checkTarget=true;
    }
    void runRunicSmash(bool cast) {
        const uint64_t* ids=leftHand?triggerLeft:triggerRight;
        const float xs[2]={leftHand?2235.f:2221.f,leftHand?2246.f:2210.f};
        for(int i=0;i<2;++i)if(auto* c=g.npc(ids[i]);c&&!c->npcUnsummoned) {
            if(cast)castSpellBy(*c,c->guid,kRunicSmashDamage,true);
            c->x=xs[i];c->y=nextTriggerPos;c->orientation=0.f;
        }
    }
    void updateAI(uint32_t diff) override {
        if(checkTarget&&!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventRunicSmashTrigger:
                nextTriggerPos+=16.f;
                if(nextTriggerPos<=-260.f)events.reschedule(kEventRunicSmashTrigger,500);
                runRunicSmash(true);
                break;
            case kEventRunicSmash:
                leftHand=urand(0,1)!=0;
                doCastSelf(leftHand?kRunicSmashLeft:kRunicSmashRight);
                nextTriggerPos=-385.f;
                runRunicSmash(false);
                events.reschedule(kEventRunicSmashTrigger,1000); // its SpellHit on itself
                events.repeat(11000);
                break;
            case kEventRunicBarrier: doCastSelf(kRunicBarrier);talk(0);events.repeat(20000);break;
            case kEventSmash: doCastVictim(kSmash);events.repeat(10000);break;
            case kEventCharge: if(const uint64_t t=selectTarget(Select::Random,0))castSpell(t,kCharge);events.repeat(15000);break;
            default: break;
        }
        if(checkTarget)doMeleeAttackIfReady();
    }
};

// port 32873 boss_thorim_ancient_rune_giant Northrend/Ulduar/Ulduar/boss_thorim.cpp
/// 4.1559 boss_thorim_ancient_rune_giant (ScriptedAI). Engaged: its Runic Might line, Rune Detonation (62526) at a random
/// target at 12 s (12 s), Stomp (62411) at its victim at 8 s (8 s), the honor guard summons stopped. An Iron Honor Guard's
/// engagement: 20 s later, then every 10 s, an Iron Honor Guard (despawning 20 s out of combat) attacking a random character
/// within 150 yd. Death: the second colossus doors open, Thorim allows the hit.
/// Deviation: Runic Fortification 62942 (its three self buffs) is refused by the generator and not cast.
struct PortAncientRuneGiant : LocalCreatureAI {
    enum : uint32_t { kRuneDetonation=62526, kStomp=62411 };
    enum : uint32_t { kEventRd=80, kEventStomp=82, kEventSpawn=83 };
    bool inCombat=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {inCombat=false;events.reset();}
    void justEngagedWith(uint64_t) override {
        inCombat=true;
        events.cancel(kEventSpawn);
        events.schedule(kEventRd,12000);
        events.schedule(kEventStomp,8000);
        talk(0);
    }
    void justDied(uint64_t) override {
        uld3::goState(*this,PortThorim::kSecondDoors,0);
        if(auto* t=instanceCreature(uld3::kBossThorim))doActionOf(*t,PortThorim::kActionAllowHit);
    }
    void doAction(int32_t action) override {if(action==PortThorim::kActionIronHonorDied)events.reschedule(kEventSpawn,20000);}
    void updateAI(uint32_t diff) override {
        if(inCombat&&!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventRd: if(const uint64_t t=selectTarget(Select::Random,0))castSpell(t,kRuneDetonation);events.repeat(12000);break;
            case kEventStomp: doCastVictim(kStomp);events.repeat(8000);break;
            case kEventSpawn:
                if(auto* c=summon(PortThorim::kIronHonorGuard,me().x,me().y,me().z,0.f,kLocalSummonTimedOutOfCombat,20000))
                    if(auto* p=uld3::randomPlayer(*this,150.f))attackStart(*c,p->guid);
                events.repeat(10000);
                break;
            default: break;
        }
        if(inCombat)doMeleeAttackIfReady();
    }
};

// port 32876 boss_thorim_arena_npcs Northrend/Ulduar/Ulduar/boss_thorim.cpp
// port 32877 boss_thorim_arena_npcs Northrend/Ulduar/Ulduar/boss_thorim.cpp
// port 32878 boss_thorim_arena_npcs Northrend/Ulduar/Ulduar/boss_thorim.cpp
// port 32904 boss_thorim_arena_npcs Northrend/Ulduar/Ulduar/boss_thorim.cpp
/// 4.1559 boss_thorim_arena_npcs (ScriptedAI). Reset: the Warbringer's Aura of Celerity (62320). With no victim: a random
/// living character in the arena (x below 2180, z below 425) attacked with 500 threat - the evoker's Runic Shield (62321)
/// one time in two, the champion's Charge (32323) one time in three. Engaged: the Warbringer's Runic Strike (62322, 8 s /
/// 8 s); the Evoker's Runic Lightning (62327) at a random target every 2.5 s, Runic Mending (62328) at the friend missing most
/// within 40 yd (else itself) every 4 s, Runic Shield every 10 s; the Champion's Whirlwind (15578, 6 s / 6 s), Charge at a
/// random target (12 s / 12 s) and Mortal Strike (35054, 8 s / 8 s); the Commoner's Low Blow (62326, 5 s / 5 s) and Pummel
/// (38313, 6 s / 6 s). The evoker melees only below 10% mana.
/// Deviation: CanAIAttack (only targets inside the arena) is the target pick alone; a disarmed champion still whirls.
struct PortThorimArenaNpc : LocalCreatureAI {
    enum : uint32_t { kAuraOfCelerity=62320, kRunicStrike=62322, kRunicLightning=62327, kRunicMending=62328, kRunicShield=62321,
                      kCharge=32323, kMortalStrike=35054, kWhirlwind=15578, kLowBlow=62326, kPummel=38313 };
    enum : uint32_t { kEventWarbringerRs=110, kEventEvokerRl=120, kEventEvokerRm=121, kEventEvokerRs=122, kEventChampionWh=130,
                      kEventChampionCh=131, kEventChampionMs=132, kEventCommonerPm=140, kEventCommonerLb=141 };
    bool isCaster=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {isCaster=entry==PortThorim::kEvoker;events.reset();if(entry==PortThorim::kWarbringer)doCastSelf(kAuraOfCelerity,true);}
    void justEngagedWith(uint64_t) override {
        if(entry==PortThorim::kWarbringer)events.schedule(kEventWarbringerRs,8000);
        else if(entry==PortThorim::kEvoker){events.schedule(kEventEvokerRl,2500);events.schedule(kEventEvokerRm,4000);events.schedule(kEventEvokerRs,10000);}
        else if(entry==PortThorim::kChampion){events.schedule(kEventChampionWh,6000);events.schedule(kEventChampionCh,12000);events.schedule(kEventChampionMs,8000);}
        else if(entry==PortThorim::kCommoner){events.schedule(kEventCommonerLb,5000);events.schedule(kEventCommonerPm,6000);}
    }
    bool selectT() {
        auto* t=uld3::randomPlayer(*this,1000.f,[](const LocalRealmPlayer& p){return p.x<=2180.f&&p.z<=425.f;});
        if(!t)return false;
        attackStart(me(),t->guid);
        addThreat(t->guid,500);
        if(entry==PortThorim::kEvoker&&urand(0,1))doCastSelf(kRunicShield);
        else if(entry==PortThorim::kChampion&&!urand(0,2))castSpell(t->guid,kCharge);
        return true;
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim()&&!selectT())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventWarbringerRs: doCastVictim(kRunicStrike);events.repeat(8000);break;
            case kEventEvokerRl: if(const uint64_t t=selectTarget(Select::Random,0))castSpell(t,kRunicLightning);events.repeat(2500);break;
            case kEventEvokerRm:
                if(auto* f=doSelectLowestHpFriendly(40.f,15))castSpell(f->guid,kRunicMending);else doCastSelf(kRunicMending);
                events.repeat(4000);
                break;
            case kEventEvokerRs: doCastSelf(kRunicShield);events.repeat(10000);break;
            case kEventChampionCh: if(const uint64_t t=selectTarget(Select::Random,0))castSpell(t,kCharge);events.repeat(12000);break;
            case kEventChampionWh: doCastSelf(kWhirlwind);events.repeat(6000);break;
            case kEventChampionMs: doCastVictim(kMortalStrike);events.repeat(8000);break;
            case kEventCommonerLb: doCastVictim(kLowBlow);events.repeat(5000);break;
            case kEventCommonerPm: doCastVictim(kPummel);events.repeat(6000);break;
            default: break;
        }
        if(!isCaster||uld3LowMana(me()))doMeleeAttackIfReady();
    }
};

// port 33054 boss_thorim_trap Northrend/Ulduar/Ulduar/boss_thorim.cpp
// port 33725 boss_thorim_trap Northrend/Ulduar/Ulduar/boss_thorim.cpp
/// 4.1559 boss_thorim_trap (NullCreatureAI): from 1 s to 10 s after its reset, and again from 60 s, a check every update for
/// a unit within 12 yd: Lightning Field (64972) on itself and the checks pause until 60 s.
/// Deviation: Paralytic Field (62241 / 63540) is refused by the generator and not cast; the nearby unit is a living
/// character (SelectNearbyTarget's hostile unit).
struct PortThorimTrap : LocalCreatureAI {
    enum : uint32_t { kLightningField=64972 };
    uint32_t checkTimer=1;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {checkTimer=1;}
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        if(!checkTimer)return;
        checkTimer+=diff;
        if((checkTimer>=1000&&checkTimer<10000)||checkTimer>=60000) {
            if(selectNearbyPlayer(12.f)){doCastSelf(kLightningField,true);checkTimer=10000;return;}
            checkTimer=1;
        }
    }
};
