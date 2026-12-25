// P16 the Icecrown Gunship Battle's creature scripts (Northrend/IcecrownCitadel/boss_icecrown_gunship_battle.cpp), included
// after local_boss_ports_icc4.inc; makeCreatureAI dispatches them. The ships and their crews are the instance's motion
// transports and static passengers (local_instance_ports.inc, LocalRealmNpc::deckTransportEntry).

struct igb {
enum : uint32_t {
    kBossGunship=2, kSkybreakerA=201580, kOrgrimsHammerA=201581, kSkybreakerH=201811, kOrgrimsHammerH=201812,
    kNpcSkybreaker=37540, kNpcOrgrimsHammer=37215, kNpcHull=37547, kNpcSafeArea=37519, kNpcMuradin=36948, kNpcSaurfang=36939,
    kNpcCannonA=36838, kNpcCannonH=36839, kNpcMarine=36950, kNpcSergeantA=36961, kNpcReaver=36957, kNpcSergeantH=36960,
    kSpellOnSkybreakerDeck=70120, kSpellOnOrgrimsHammerDeck=70121, kSpellAchievement=72959,
    kActionSpawnMage=1, kActionShipVisitsSelf=5, kActionShipVisitsEnemy=6, kActionShipVisitsSelf2=7, kActionShipVisitsEnemy2=8,
    kSayMuradinVictory=13, kSayMuradinWipe=14, kSaySaurfangVictory=12, kSaySaurfangWipe=13,
    kAshenVerdict=1156, kReputationBossKill=250,
};
// I'm on a Boat (4536 / 4612): its achievement_im_on_a_boat criteria, answered in the instance's criteria flags.
static constexpr uint32_t kImOnABoatCriteria[4]={12777,13079,13080,13081};
// SPELL_TELEPORT_PLAYERS_ON_VICTORY (72340) and _ON_RESET_A / _H (70446 / 71284): spell_target_position.
static constexpr float kVictoryTeleport[4]={-548.983f,2211.24f,539.29f,0.00576f};
static constexpr float kResetTeleportA[4]={-437.078f,2390.1f,191.233f,1.5708f};
static constexpr float kResetTeleportH[4]={-437.447f,2032.51f,191.234f,4.73831f};
static bool horde(Impl& g,uint32_t instanceId){const auto t=g.icecrownCitadelTeams.find(instanceId);return t!=g.icecrownCitadelTeams.end()&&t->second==1;}
static uint32_t playersShip(Impl& g,uint32_t instanceId){return horde(g,instanceId)?kOrgrimsHammerH:kSkybreakerA;}
static uint32_t enemyShip(Impl& g,uint32_t instanceId){return horde(g,instanceId)?kSkybreakerH:kOrgrimsHammerA;}
// P20 LAN272 InstanceScript::GetCreature(DATA_THE_SKYBREAKER / DATA_ORGRIMS_HAMMER): the instance's ship creature of that entry.
static LocalRealmNpc* shipCreature(Impl& g,uint32_t instanceId,uint32_t entry){
    for(auto& m:g.npcs)if(m.entry==entry&&m.instanceId==instanceId&&!m.npcDespawned&&!m.npcUnsummoned)return &m;
    return nullptr;
}
};

// port 37540 npc_gunship Northrend/IcecrownCitadel/boss_icecrown_gunship_battle.cpp
// port 37215 npc_gunship Northrend/IcecrownCitadel/boss_icecrown_gunship_battle.cpp
/// P16 npc_gunship (The Skybreaker 37540 / Orgrim's Hammer 37215, a NullCreatureAI on its ship): no damage outside the
/// battle; the blow that would kill it runs JustDied instead and leaves it at 1 health; the enemy ship's first fall below 90 %
/// asks the players' captain for the first mage (ACTION_SPAWN_MAGE). JustDied (once, while the battle is IN_PROGRESS):
/// DONE when it is the enemy ship's, else FAIL; both ships' Check for Players stopped; every Gunship Hull of its ship explodes
/// (72137 victory / 72134 wipe, local_instance_ports.inc's explosions); the players' cannons eject their riders and lose their
/// vehicle kit; the players' captain's victory / wipe line. Victory: both ships move on, the players on the enemy ship are
/// teleported home (72340), the instance's characters are the Achievement spell's (72959) targets and gain 250 with the Ashen
/// Verdict (73843), the boarding Marines / Sergeants / Reavers go. A wipe: 8 s later (ResetEncounterEvent) the players are
/// teleported to the start (70446 / 71284) and both ships with their passengers removed. UpdateAI (WipeGunshipBlizzlike):
/// with no living character off a vehicle the players' ship dies. SetGUID / GetData: the ship visits of I'm on a Boat -
/// a character's entry into the enemy ship's deck area and back twice on 10-player (once on 25), the second departure failing
/// it; the On Skybreaker / Orgrim's Hammer Deck area auras of the Safe Area (IGB) triggers (50 yd) are the entries, polled
/// here by the players' ship (spell_igb_on_gunship_deck_aura::HandleApply).
/// P20 LAN272 SendEncounterUnit: its JustDied disengages the other ship, then itself; the captains' ACTION_ENEMY_GUNSHIP_TALK
/// engages the enemy ship at priority 1 and the players' at 2.
/// DEVIATIONS: the zone music is not carried; "on the enemy ship" for the victory teleport is the
/// character's distance to the enemy ship's creature (50 yd, nearer to it than to its own) - the realm keeps no passenger set.
struct PortIgbGunship : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    std::map<uint64_t,uint32_t> shipVisits;
    std::map<uint64_t,uint8_t> deckArea; // character -> the deck area it stands in (1 Skybreaker, 2 Orgrim's Hammer, 0 none)
    bool died=false,summonedFirstMage=false;
    uint32_t deckPollMs=0;
    bool horde(){return igb::horde(g,me().instanceId);}
    bool onEnemyShip(){return me().deckTransportEntry==igb::enemyShip(g,me().instanceId);}
    void reset() override {sightAggro=false;setReactState(0);setCombatMovement(false);}
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(bossState(igb::kBossGunship)!=kLocalBossInProgress){damage=0;return;}
        if(damage>=me().health){onDeath();damage=me().health?me().health-1:0;return;}
        if(summonedFirstMage||!onEnemyShip()||!healthBelowPctDamaged(90,damage))return;
        summonedFirstMage=true;
        if(auto* captain=findNearestCreature(horde()?igb::kNpcMuradin:igb::kNpcSaurfang,200.f))doActionOf(*captain,igb::kActionSpawnMage);
    }
    void justDied(uint64_t) override {onDeath();}
    void onDeath() {
        if(died||bossState(igb::kBossGunship)!=kLocalBossInProgress)return;
        died=true;
        const uint32_t instanceId=me().instanceId;
        const bool victory=onEnemyShip();
        setBossState(igb::kBossGunship,victory?kLocalBossDone:kLocalBossFail);
        if(auto* other=igb::shipCreature(g,instanceId,me().entry==igb::kNpcOrgrimsHammer?igb::kNpcSkybreaker:igb::kNpcOrgrimsHammer))
            sendEncounterUnit(kEncounterFrameDisengage,*other); // P20 LAN272
        sendEncounterUnit(kEncounterFrameDisengage,me());
        g.icecrownGunshipCheckForPlayers.erase(instanceId); // both ships' Check for Players
        g.icecrownGunshipExplode(instanceId,me().deckTransportEntry,victory);
        // The players' cannons: SPELL_EJECT_ALL_PASSENGERS, SMSG_PLAYER_VEHICLE_DATA 0, RemoveVehicleKit.
        const uint32_t cannon=horde()?igb::kNpcCannonH:igb::kNpcCannonA,ours=igb::playersShip(g,instanceId);
        for(auto& m:g.npcs)if(m.entry==cannon&&m.instanceId==instanceId&&m.deckTransportEntry==ours) {
            g.igbCannonsRemoved.insert(m.guid);
            if(std::any_of(players().begin(),players().end(),[&](const auto* p){return p&&p->vehicleGuid==m.guid;}))g.pendingVehicleEjects.push_back(m.guid);
        }
        if(auto* captain=findNearestCreature(horde()?igb::kNpcSaurfang:igb::kNpcMuradin,200.f))
            talkOf(*captain,horde()?(victory?igb::kSaySaurfangVictory:igb::kSaySaurfangWipe):(victory?igb::kSayMuradinVictory:igb::kSayMuradinWipe));
        if(victory) {
            g.enableMotionTransport(instanceId,ours,true);
            g.enableMotionTransport(instanceId,me().deckTransportEntry,true);
            const auto* own=findNearestCreature(horde()?igb::kNpcOrgrimsHammer:igb::kNpcSkybreaker,500.f);
            for(auto* p:players()) {
                if(!p||p->mapId!=me().mapId||p->instanceId!=instanceId)continue;
                // 72340: the characters on the enemy ship, to the players' ship.
                const float dEnemy=distance2(p->x,p->y,p->z,me().x,me().y,me().z);
                if(!p->dead&&dEnemy<=50.f*50.f&&(!own||dEnemy<distance2(p->x,p->y,p->z,own->x,own->y,own->z)))
                    g.uld5TeleportPlayer(*p,igb::kVictoryTeleport[0],igb::kVictoryTeleport[1],igb::kVictoryTeleport[2],igb::kVictoryTeleport[3]);
                // 72959 Achievement (conditions: players; BE_SPELL_TARGET) and 73843's EffectReputation.
                g.achievementEvent(*p,LocalAchievementType::BeSpellTarget,igb::kSpellAchievement);
                g.achievementEvent(*p,LocalAchievementType::BeSpellTarget2,igb::kSpellAchievement);
                if(localReputationFaction(g.factionReputationBases,igb::kAshenVerdict)) {
                    const float gain=localCalculateReputationGain(*p,LocalReputationSource::Spell,float(igb::kReputationBossKill),igb::kAshenVerdict,false,0,
                                                                  localReputationGainAuraBonus(*p,&*g.content));
                    localSetReputation(*p,g.factionReputationBases,igb::kAshenVerdict,gain,true,false);
                }
            }
            for(auto& m:g.npcs)if(m.instanceId==instanceId&&!m.dead&&(m.entry==igb::kNpcMarine||m.entry==igb::kNpcSergeantA||m.entry==igb::kNpcReaver||m.entry==igb::kNpcSergeantH))
                despawnOrUnsummon(m);
        } else g.icecrownGunshipResetMs[instanceId]=8000; // ResetEncounterEvent
        LOG_INFO("[LOCAL_IGB] battle ",victory?"won":"lost"," instance=",instanceId);
    }
    void setGuid(uint64_t player,int32_t id) override {
        if(id!=int32_t(igb::kActionShipVisitsEnemy)&&id!=int32_t(igb::kActionShipVisitsSelf))return;
        auto it=shipVisits.find(player);
        if(it==shipVisits.end()) {
            if(id==int32_t(igb::kActionShipVisitsEnemy))shipVisits[player]=igb::kActionShipVisitsEnemy;
        } else if(it->second) { // 0: the achievement already failed
            if(id==int32_t(igb::kActionShipVisitsSelf)) {
                if(it->second==igb::kActionShipVisitsEnemy)it->second=igb::kActionShipVisitsSelf;
                else if(it->second==igb::kActionShipVisitsEnemy2)it->second=igb::kActionShipVisitsSelf2;
            } else {
                if(it->second==igb::kActionShipVisitsSelf)it->second=is25ManRaid()?0u:uint32_t(igb::kActionShipVisitsEnemy2);
                else if(it->second==igb::kActionShipVisitsSelf2)it->second=0;
            }
        }
        const bool met=getData(igb::kActionShipVisitsEnemy)==1;
        setInstanceCriteria(igb::kImOnABoatCriteria[0],igb::kImOnABoatCriteria[1],met);
        setInstanceCriteria(igb::kImOnABoatCriteria[2],igb::kImOnABoatCriteria[3],met);
    }
    uint32_t getData(uint32_t id) override {
        if(id!=igb::kActionShipVisitsEnemy)return 0;
        for(const auto& v:shipVisits)if(v.second==0)return 0;
        return 1;
    }
    void updateAI(uint32_t diff) override {
        const uint32_t instanceId=me().instanceId;
        // The deck areas (Safe Area (IGB)'s On ... Deck, 50 yd): the players' ship hears each entry.
        if(me().entry==(horde()?igb::kNpcOrgrimsHammer:igb::kNpcSkybreaker)&&(deckPollMs+=diff)>=500) {
            deckPollMs=0;
            for(auto* p:players()) {
                if(!p||p->dead||p->mapId!=me().mapId||p->instanceId!=instanceId)continue;
                uint8_t area=0;
                for(const auto& s:g.npcs)if(s.entry==igb::kNpcSafeArea&&!s.dead&&s.instanceId==instanceId&&distance2(s.x,s.y,s.z,p->x,p->y,p->z)<=50.f*50.f)
                    {area=s.deckTransportEntry==igb::kSkybreakerA||s.deckTransportEntry==igb::kSkybreakerH?1:2;break;}
                auto& was=deckArea[p->guid];
                if(area&&area!=was) {
                    const bool enemy=area==(horde()?1:2); // On Skybreaker Deck is the enemy's for the Horde
                    setGuid(p->guid,enemy?igb::kActionShipVisitsEnemy:igb::kActionShipVisitsSelf);
                }
                was=area;
            }
        }
        if(bossState(igb::kBossGunship)!=kLocalBossInProgress)return;
        // WipeGunshipBlizzlike: nobody alive off the cannons - the players' ship is killed.
        const bool onDeck=std::any_of(players().begin(),players().end(),[&](const auto* p){
            return p&&p->mapId==me().mapId&&p->instanceId==instanceId&&!p->dead&&!p->vehicleGuid;});
        if(!onDeck)if(auto* ship=findNearestCreature(horde()?igb::kNpcOrgrimsHammer:igb::kNpcSkybreaker,500.f))g.npcKillSelf(*ship,players());
    }
};

// ---------------------------------------------------------------- the captains
/// PassengerController's slots (PassengerSlots): the freeze mage, the two portal mages, the riflemen / axethrowers (four more
/// on 25-player), the mortars / rocketeers (two more on 25), the marines / reavers (two more on 25), the sergeants (one more
/// on 25); entry, hull-local target position, respawn cooldown (s).
struct IgbSlot { uint32_t entry; float x,y,z,o; uint32_t cooldown; };
static constexpr uint32_t kIgbSlots=21;
static constexpr IgbSlot kIgbSkybreakerSlots[kIgbSlots]={
    {37116,-9.479858f,0.05663967f,20.77026f,4.729842f,0},
    {37116,6.385986f,4.978760f,20.55417f,4.694936f,0},{37116,6.579102f,-4.674561f,20.55060f,1.553343f,0},
    {36969,-29.563900f,-17.95801f,20.73837f,4.747295f,30},{36969,-18.017210f,-18.82056f,20.79150f,4.747295f,30},
    {36969,-9.1193850f,-18.79102f,20.58887f,4.712389f,30},{36969,-0.3364258f,-18.87183f,20.56824f,4.712389f,30},
    {36969,-34.705810f,-17.67261f,20.51523f,4.729842f,30},{36969,-23.562010f,-18.28564f,20.67859f,4.729842f,30},
    {36969,-13.602780f,-18.74268f,20.59622f,4.712389f,30},{36969,-4.3350220f,-18.84619f,20.58234f,4.712389f,30},
    {36978,-31.70142f,18.02783f,20.77197f,4.712389f,30},{36978,-9.368652f,18.75806f,20.65335f,4.712389f,30},
    {36978,-20.40851f,18.40381f,20.50647f,4.694936f,30},{36978,0.1585693f,18.11523f,20.41949f,4.729842f,30},
    {36950,6.666975f,0.013001f,20.87888f,0.0f,0},{36950,6.666975f,0.013001f,20.87888f,0.0f,0},
    {36950,6.666975f,0.013001f,20.87888f,0.0f,0},{36950,6.666975f,0.013001f,20.87888f,0.0f,0},
    {36961,6.666975f,0.013001f,20.87888f,0.0f,0},{36961,6.666975f,0.013001f,20.87888f,0.0f,0}};
static constexpr IgbSlot kIgbOrgrimsHammerSlots[kIgbSlots]={
    {37117,13.58548f,0.3867192f,34.99243f,1.53589f,0},
    {37117,47.29290f,-4.308941f,37.55550f,1.570796f,0},{37117,47.34621f,4.032004f,37.70952f,4.817109f,0},
    {36968,-12.09280f,27.65942f,33.58557f,1.53589f,30},{36968,-3.170555f,28.30652f,34.21082f,1.53589f,30},
    {36968,14.928040f,26.18018f,35.47803f,1.53589f,30},{36968,24.703310f,25.36584f,35.97845f,1.53589f,30},
    {36968,-16.65302f,27.59668f,33.18726f,1.53589f,30},{36968,-8.084572f,28.21448f,33.93805f,1.53589f,30},
    {36968,7.594765f,27.41968f,35.00775f,1.53589f,30},{36968,20.763390f,25.58215f,35.75287f,1.53589f,30},
    {36982,-11.44849f,-25.71838f,33.64343f,1.518436f,30},{36982,12.30336f,-25.69653f,35.32373f,1.518436f,30},
    {36982,-0.05931854f,-25.46399f,34.50592f,1.518436f,30},{36982,27.62149000f,-23.48108f,36.12708f,1.518436f,30},
    {36957,47.550990f,-0.101778f,37.61111f,0.0f,0},{36957,47.550990f,-0.101778f,37.61111f,0.0f,0},
    {36957,47.550990f,-0.101778f,37.61111f,0.0f,0},{36957,47.550990f,-0.101778f,37.61111f,0.0f,0},
    {36960,47.550990f,-0.101778f,37.61111f,0.0f,0},{36960,47.550990f,-0.101778f,37.61111f,0.0f,0}};
enum IgbSlotIndex : uint32_t { kSlotFreezeMage=0, kSlotMage1=1, kSlotMage2=2, kSlotRifleman1=3, kSlotRifleman4=6, kSlotRifleman8=10,
    kSlotMortar1=11, kSlotMortar2=12, kSlotMortar4=14, kSlotMarine1=15, kSlotMarine2=16, kSlotMarine4=18, kSlotSergeant1=19, kSlotSergeant2=20 };

// port 36948 npc_muradin_bronzebeard_igb Northrend/IcecrownCitadel/boss_icecrown_gunship_battle.cpp
// port 36939 npc_high_overlord_saurfang_igb Northrend/IcecrownCitadel/boss_icecrown_gunship_battle.cpp
/// P16 the captains: Muradin Bronzebeard (36948, The Skybreaker) and High Overlord Saurfang (36939, Orgrim's Hammer) - one
/// port, the two scripts differing only in their ship, lines and times. The gossip (the players' captain): no more gossip, its
/// ship moves on, the intro lines, the enemy ship created (Orgrim's Hammer A 201581 at 28 s / The Skybreaker H 201811 at
/// 24.6 s). ACTION_ENEMY_GUNSHIP_TALK (the enemy ship's EVENT_ENEMY_GUNSHIP_COMBAT): the battle IN_PROGRESS, the other
/// captain's ACTION_SPAWN_ALL_ADDS, the lines, the players kept in combat, the players' ship's Check for Players.
/// ACTION_SPAWN_ALL_ADDS (the enemy captain): the boarding waves every minute from 12 s (the portal mages, the marines /
/// reavers and sergeants, the Teleport Portal 37227 on its ship 21 s and the Teleport Exit 37488 on the players' ship 23 s),
/// the riflemen / axethrowers and mortars / rocketeers refilled every 1.5 s, the opening adds. ACTION_SPAWN_MAGE: the freeze
/// mage (no sooner than 45 s after the captain's creation), again 30-33.5 s after its slot clears. ACTION_EXIT_SHIP: walks
/// off and despawns after 18 s. In combat: Friendly Boss Damage Mod on the players' captain, Battle Fury, Cleave every
/// 4-8 s, Rending Throw at a target out of melee reach, Taste of Blood below 65 %, never below 1 health; a victim on the
/// upper deck (z >= 478) sends it home instead of chasing. The adds' slots (PassengerController) pool the mages, riflemen and
/// mortars and wait out their cooldowns; a summon stands on the captain's ship (TEMPSUMMON_CORPSE_TIMED_DESPAWN 15 s) and
/// hears ACTION_SET_SLOT.
/// DEVIATIONS: CanAIAttack's deck and Y limits are not carried (the realm's threat decides the targets); SetInCombatWith is
/// the zone's combat (SetInCombatWithZone); the exit is a straight walk to the path's last point; the adds' death grip
/// immunity is not carried.
struct PortIgbCaptain : LocalCreatureAI {
    enum : uint32_t { evIntro1=1,evIntro2,evSummonShip,evIntro3,evIntro4,evIntro5,evIntro6,evIntro7,evKeepInCombat,evSummonMage,evAdds,evAddsBoardYell,
                      evCheckRifleman,evCheckMortar,evCleave,
                      kFriendlyBossDamageMod=70339, kBattleFury=69637, kCleave=15284, kTasteOfBlood=69634, kRendingThrow=70309,
                      kTeleportPortal=37227, kTeleportExit=37488, kActionSpawnMage=1, kActionSpawnAllAdds=2, kActionClearSlot=3, kActionSetSlot=4 };
    using LocalCreatureAI::LocalCreatureAI;
    std::array<uint64_t,kIgbSlots> slots{};std::array<int64_t,kIgbSlots> cooldowns{};
    int64_t firstMageAt=0,riflemanYellAt=0,mortarYellAt=0;bool constructed=false;uint32_t checkMs=1000;
    bool muradin() const {return entry==igb::kNpcMuradin;}
    static int64_t nowS(){return int64_t(std::time(nullptr));}
    const IgbSlot* slotTable() const {return muradin()?kIgbSkybreakerSlots:kIgbOrgrimsHammerSlots;}
    LocalRealmNpc* otherCaptain(){return findNearestCreature(muradin()?igb::kNpcSaurfang:igb::kNpcMuradin,200.f);}
    void reset() override {
        if(!constructed){constructed=true;firstMageAt=nowS()+45;}
        events.cancel(evCleave);
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t) override {
        if(!(g.npcEffectiveFlags(me())&1u))return;
        setNpcFlags(g.npcEffectiveFlags(me())&~1u); // RemoveNpcFlag(UNIT_NPC_FLAG_GOSSIP)
        if(auto* p=playerUnit(player))g.gossipClose(*p);
        g.enableMotionTransport(me().instanceId,me().deckTransportEntry,true);
        if(muradin()){events.schedule(evIntro1,5000);events.schedule(evIntro2,10000);events.schedule(evSummonShip,28000);
                      events.schedule(evIntro3,33000);events.schedule(evIntro4,39000);events.schedule(evIntro5,45000);}
        else{events.schedule(evIntro1,5000);events.schedule(evIntro2,16000);events.schedule(evSummonShip,24600);
             events.schedule(evIntro3,29600);events.schedule(evIntro4,39200);}
    }
    void justEngagedWith(uint64_t) override {
        if(igb::horde(g,me().instanceId)!=muradin()&&!unitHasAura(guid,kFriendlyBossDamageMod))doCastSelf(kFriendlyBossDamageMod,true);
        if(!unitHasAura(guid,kBattleFury))doCastSelf(kBattleFury,true);
        events.cancel(evCleave);events.schedule(evCleave,urand(3000,6000));
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(healthBelowPctDamaged(65,damage)&&!unitHasAura(guid,kTasteOfBlood))doCastSelf(kTasteOfBlood,true);
        if(damage>=me().health)damage=me().health?me().health-1:0;
    }
    void doAction(int32_t action) override {
        if(action==-369390) { // ACTION_ENEMY_GUNSHIP_TALK
            setBossState(igb::kBossGunship,kLocalBossInProgress);
            if(auto* other=otherCaptain())doActionOf(*other,kActionSpawnAllAdds);
            talk(muradin()?5:4); // SAY_MURADIN_INTRO_6 / SAY_SAURFANG_INTRO_5
            events.schedule(evIntro6,muradin()?5000:4000);events.schedule(evIntro7,11000);events.schedule(evKeepInCombat,1);
            // P20 LAN272 Muradin's: Orgrim's Hammer 1, The Skybreaker 2; Saurfang's: The Skybreaker 1, Orgrim's Hammer 2.
            for(const auto& [ship,priority]:{std::pair{muradin()?igb::kNpcOrgrimsHammer:igb::kNpcSkybreaker,uint8_t(1)},
                                             std::pair{muradin()?igb::kNpcSkybreaker:igb::kNpcOrgrimsHammer,uint8_t(2)}})
                if(auto* m=igb::shipCreature(g,me().instanceId,ship))sendEncounterUnit(kEncounterFrameEngage,*m,priority);
            g.icecrownGunshipCheckForPlayers[me().instanceId]=0; // the players' ship's Check for Players
        } else if(action==int32_t(kActionSpawnMage)) {
            const int64_t now=nowS();
            events.schedule(evSummonMage,firstMageAt>now?uint32_t((firstMageAt-now)*1000):1u);
        } else if(action==int32_t(kActionSpawnAllAdds)) {
            events.schedule(evAdds,12000);events.schedule(evCheckRifleman,13000);events.schedule(evCheckMortar,13000);
            if(is25ManRaid())summonSlots(kSlotMage1,kSlotMortar4);
            else{summonSlots(kSlotMage1,kSlotMage2);summonSlots(kSlotMortar1,kSlotMortar2);summonSlots(kSlotRifleman1,kSlotRifleman4);}
        } else if(action==-369391) { // ACTION_EXIT_SHIP: the exit path's end (MuradinExitPath / SaurfangExitPath), walking
            float x,y,z,o;
            if(g.deckToWorld(me().instanceId,me().deckTransportEntry,muradin()?-14.88477f:15.33203f,muradin()?25.20844f:-30.42621f,
                             muradin()?21.59985f:35.93796f,0.f,x,y,z,o))movePoint(0,x,y,z);
            me().npcDespawnPending=true;me().npcDespawnDelayMs=18000;
        }
    }
    void setData(uint32_t type,uint32_t data) override {
        if(type!=kActionClearSlot||data>=kIgbSlots)return;
        slots[data]=0;cooldowns[data]=nowS()+slotTable()[data].cooldown;
        if(data==kSlotFreezeMage)events.schedule(evSummonMage,urand(30000,33500));
    }
    /// PassengerController::SummonCreatures(first, last): the empty slots out of their cooldown, true when one was summoned.
    bool summonSlots(uint32_t first,uint32_t last) {
        bool summoned=false;const int64_t now=nowS();
        const float sx=muradin()?15.91131f:60.728395f,sy=0.f,sz=muradin()?20.4628f:38.93467f,so=3.14159265f; // the adds' spawn point
        for(uint32_t i=first;i<=last&&i<kIgbSlots;++i) {
            if(cooldowns[i]>now)continue;
            if(slots[i])if(auto* current=g.npc(slots[i]);current&&!current->dead)continue;
            const float angle=float(urand(0,1000))/1000.f*3.14159265f-1.5707963f;
            float x,y,z,o;
            if(!g.deckToWorld(me().instanceId,me().deckTransportEntry,sx+2.f*std::cos(angle),sy+2.f*std::sin(angle),sz,so,x,y,z,o))return summoned;
            auto* passenger=summon(slotTable()[i].entry,x,y,z,o,kLocalSummonCorpseTimed,15000);
            if(!passenger)continue;
            const uint64_t pg=passenger->guid;
            g.deckBoard(*passenger,me().deckTransportEntry);
            if(i>=kSlotMage1&&i<=kSlotMortar4){slots[i]=pg;cooldowns[i]=0;}
            if(auto* placed=g.npc(pg))if(auto* ai=g.bindAI(*placed,players()))ai->setData(kActionSetSlot,i);
            summoned=true;
        }
        return summoned;
    }
    void updateAI(uint32_t diff) override {
        if(bossState(igb::kBossGunship)==kLocalBossInProgress) {
            if(const uint64_t v=victim()) {
                float x,y,z;
                if(unitPosition(v,x,y,z)) {
                    if(z>=478.f){holdChase(true);movePoint(0,me().homeX,me().homeY,me().homeZ);}
                    else holdChase(false);
                }
            }
            if(checkMs<=diff) {
                checkMs=1000;
                for(auto* p:players())if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&g.npcCanAttack(*p,me()))addThreat(p->guid,1);
            } else checkMs-=diff;
        }
        const bool hasVictim=updateVictim();
        events.update(diff);
        switch(events.execute()) {
            case 0:break;
            case evIntro1:talk(0);break;
            case evIntro2:talk(1);break;
            case evSummonShip:g.createMotionTransport(muradin()?igb::kOrgrimsHammerA:igb::kSkybreakerH,me().mapId,me().instanceId);break;
            case evIntro3:talk(2);break;
            case evIntro4:talk(3);break;
            case evIntro5:talk(4);break;
            case evIntro6:if(auto* other=otherCaptain())talkOf(*other,muradin()?6:7);break; // SAY_SAURFANG_INTRO_A / SAY_MURADIN_INTRO_H
            case evIntro7:talk(muradin()?6:5);break; // SAY_MURADIN_INTRO_7 / SAY_SAURFANG_INTRO_6
            case evKeepInCombat:
                if(bossState(igb::kBossGunship)==kLocalBossInProgress){setInCombatWithZone();events.schedule(evKeepInCombat,4000);}
                break;
            case evSummonMage:talk(muradin()?12:11);summonSlots(kSlotFreezeMage,kSlotFreezeMage);break; // SORCERERS / MAGES
            case evAdds: {
                talk(muradin()?9:8); // ENTER_ORGRIMMS_HAMMER / ENTER_SKYBREAKER
                summonSlots(kSlotMage1,kSlotMage2);
                summonSlots(kSlotMarine1,is25ManRaid()?kSlotMarine4:kSlotMarine2);
                summonSlots(kSlotSergeant1,is25ManRaid()?kSlotSergeant2:kSlotSergeant1);
                float x,y,z,o;
                const auto& portal=slotTable()[kSlotMarine1];
                if(g.deckToWorld(me().instanceId,me().deckTransportEntry,portal.x,portal.y,portal.z,0.f,x,y,z,o))
                    summon(kTeleportPortal,x,y,z,o,kLocalSummonTimed,21000);
                // the exit on the players' ship: OrgrimsHammerTeleportExit / SkybreakerTeleportExit
                if(g.deckToWorld(me().instanceId,igb::playersShip(g,me().instanceId),muradin()?7.461699f:-17.55738f,muradin()?0.158853f:-0.090421f,
                                 muradin()?35.72989f:21.18366f,0.f,x,y,z,o))summon(kTeleportExit,x,y,z,o,kLocalSummonTimed,23000);
                events.schedule(evAddsBoardYell,6000);events.schedule(evAdds,60000);
                break;
            }
            case evAddsBoardYell:if(auto* other=otherCaptain())talkOf(*other,muradin()?7:8);break; // SAY_SAURFANG_BOARD / SAY_MURADIN_BOARD
            case evCheckRifleman:
                if(summonSlots(kSlotRifleman1,is25ManRaid()?kSlotRifleman8:kSlotRifleman4)&&riflemanYellAt<nowS()){talk(muradin()?10:9);riflemanYellAt=nowS()+5;}
                events.schedule(evCheckRifleman,1500);
                break;
            case evCheckMortar:
                if(summonSlots(kSlotMortar1,is25ManRaid()?kSlotMortar4:kSlotMortar2)&&mortarYellAt<nowS()){talk(muradin()?11:10);mortarYellAt=nowS()+5;}
                events.schedule(evCheckMortar,1500);
                break;
            case evCleave:if(victim())doCastVictim(kCleave);events.schedule(evCleave,urand(4000,8000));break;
            default:break;
        }
        if(!hasVictim||casting())return;
        if(withinMeleeRange(victim()))doMeleeAttackIfReady();
        else if(attackReady()){setFacing(angleTo(victim()));doCastVictim(kRendingThrow);me().attackTimer=1.5f;} // resetAttackTimer (1500 ms)
    }
};

// ---------------------------------------------------------------- the crews
// port 37116 npc_gunship_mage Northrend/IcecrownCitadel/boss_icecrown_gunship_battle.cpp
// port 37117 npc_gunship_mage Northrend/IcecrownCitadel/boss_icecrown_gunship_battle.cpp
// port 36969 npc_gunship_gunner Northrend/IcecrownCitadel/boss_icecrown_gunship_battle.cpp
// port 36968 npc_gunship_gunner Northrend/IcecrownCitadel/boss_icecrown_gunship_battle.cpp
// port 36978 npc_gunship_rocketeer Northrend/IcecrownCitadel/boss_icecrown_gunship_battle.cpp
// port 36982 npc_gunship_rocketeer Northrend/IcecrownCitadel/boss_icecrown_gunship_battle.cpp
// port 36950 npc_gunship_boarding_add Northrend/IcecrownCitadel/boss_icecrown_gunship_battle.cpp
// port 36957 npc_gunship_boarding_add Northrend/IcecrownCitadel/boss_icecrown_gunship_battle.cpp
// port 36961 npc_gunship_boarding_leader Northrend/IcecrownCitadel/boss_icecrown_gunship_battle.cpp
// port 36960 npc_gunship_boarding_leader Northrend/IcecrownCitadel/boss_icecrown_gunship_battle.cpp
/// P16 the enemy captain's adds (gunship_npc_AI, npc_gunship_boarding_addAI and their scripts) - one port, by entry.
/// ACTION_SET_SLOT: passive, the slot's position on its ship as home (a boarder walks to the portal 3 s apart, by slot); on
/// arrival the slot's facing, Battle Experience (71201) and its BattleExperienceEvent (Experienced 71188 after 100 s, Veteran
/// 71193 70 s later, Elite 71195 60 s later, Berserk 72525 90 s later on heroic), aggressive. A mage roots: the freeze mage
/// engages the nearest character within 50 yd and casts Below Zero (69705, 0.5 s: every cannon stunned 15 min, its heat 0
/// and its riders ejected - spell_igb_below_zero), the portal mages channel (Shadow Channeling 43897). A gunner roots and
/// shoots (Shoot 70162 / Hurl Axe 70161 as its attack) at the characters on the players' ship, Burning Pitch when none is.
/// A rocketeer roots and every 9 s Rocket Artillery (70609 / 69678: a random character on the players' ship below the upper
/// deck - spell_igb_rocket_artillery - gets 69679's 5 s cast and missile, 69680's 6300-7700 fire within 4 yd at its spot, and
/// the players' ship 5000 Burning Pitch - spell_igb_rocket_artillery_explosion). A boarder, arrived, has its home on the
/// players' ship's teleport exit (2 yd around) and Teleport to Enemy Ship (70104) puts it there (still its ship's passenger);
/// it fights the characters on the players' ship, Burning Pitch when none is, Desperate Resolve (69647) below 25 % once; a
/// sergeant adds Bladestorm (69652, 13-18 s then 25-30 s) and Wounding Strike (69651, 5-10 s then 7-13 s). Burning Pitch
/// (TriggerBurningPitch: 70403 / 70397 every 3-4 s): a random Gunship Hull of the players' ship, 71335 / 71339's 2.5 / 3 s
/// cast at it, then 8000 fire on the players' ship (70383 / 70374) and the hull's Burning Pitch fire (69660: 2500 a second
/// within 5 yd for 3 s). JustDied clears its slot at its captain. Nothing acts outside the battle or while passive.
/// DEVIATIONS: "on the players' ship" is the nearer ship creature (within 70 yd) to the character - the realm keeps no
/// passenger set; Rocket Artillery's map height test and the missile visuals are not carried.
struct PortIgbCrew : LocalCreatureAI {
    enum : uint32_t { kBattleExperience=71201, kBelowZero=69705, kShadowChanneling=43897, kShoot=70162, kHurlAxe=70161,
                      kBladestorm=69652, kWoundingStrike=69651, kDesperateResolve=69647, kActionClearSlot=3, kActionSetSlot=4,
                      kPrepath=1003, evBladestorm=1, evWoundingStrike, evExperience, evMove };
    using LocalCreatureAI::LocalCreatureAI;
    uint32_t index=UINT32_MAX,level=0,checkMs=1000,pitchReadyMs=0,pitchCastMs=0,artilleryMs=0,belowZeroMs=0;bool anyValid=true,usedResolve=false,arrived=false;
    uint64_t pitchHull=0;uint32_t bladestormMs=0,bladestormTickMs=0;
    bool mage() const {return entry==37116||entry==37117;}
    bool gunner() const {return entry==36969||entry==36968;}
    bool rocketeer() const {return entry==36978||entry==36982;}
    bool leader() const {return entry==36961||entry==36960;}
    bool boarder() const {return leader()||entry==36950||entry==36957;}
    const IgbSlot* slot() const {
        if(index>=kIgbSlots)return nullptr;
        return &(igb::horde(g,self->instanceId)?kIgbSkybreakerSlots:kIgbOrgrimsHammerSlots)[index];
    }
    void reset() override {sightAggro=false;}
    void setData(uint32_t type,uint32_t data) override {
        if(type!=kActionSetSlot||data>=kIgbSlots)return;
        index=data;setReactState(0);
        if(boarder()){events.schedule(evMove,1+3000*(index-kSlotMarine1));return;} // DelayedMovementEvent
        moveToSlot();
    }
    void moveToSlot() {
        const auto* s=slot();float x,y,z,o;
        if(!s||!g.deckToWorld(me().instanceId,me().deckTransportEntry,s->x,s->y,s->z,s->o,x,y,z,o))return;
        if(!boarder()){me().homeX=x;me().homeY=y;me().homeZ=z;me().deckX=s->x;me().deckY=s->y;me().deckZ=s->z;me().deckOrientation=s->o;}
        movePoint(kPrepath,x,y,z);
    }
    void movementInform(uint32_t,uint32_t id) override {
        if(id!=kPrepath||!slot()||arrived)return;
        arrived=true;
        float x,y,z,o;
        if(g.deckToWorld(me().instanceId,me().deckTransportEntry,0.f,0.f,0.f,slot()->o,x,y,z,o))setFacing(o);
        level=0;events.schedule(evExperience,100000);/* Battle Experience 71201: a proc aura that never procs (spell_igb_battle_experience_check) - nothing to carry */setReactState(2);
        if(mage()||gunner()||rocketeer()){setCombatMovement(false);holdChase(true);} // SetControlled(true, UNIT_STATE_ROOT)
        if(mage()) {
            if(index==kSlotFreezeMage) {
                if(const uint64_t p=selectNearbyPlayer(50.f)){setInCombatWithZone();addThreat(p,1);}
                belowZeroMs=500; // Below Zero's cast
            } else if(index==kSlotMage1||index==kSlotMage2)doCastSelf(kShadowChanneling,true);
        }
        if(boarder()) {
            // the players' ship's teleport exit, 2 yd around, then Teleport to Enemy Ship
            const bool horde=igb::horde(g,me().instanceId);
            const float ang=float(urand(0,1000))/1000.f*6.2831853f;
            if(g.deckToWorld(me().instanceId,igb::playersShip(g,me().instanceId),horde?7.461699f:-17.55738f,horde?0.158853f:-0.090421f,
                             horde?35.72989f:21.18366f,0.f,x,y,z,o)) {
                x+=2.f*std::cos(ang);y+=2.f*std::sin(ang);
                nearTeleportTo(x,y,z,o);me().homeX=x;me().homeY=y;me().homeZ=z;
                g.deckBoard(me(),me().deckTransportEntry); // still its own ship's passenger (RelocateTransportOffset)
            }
        }
    }
    void justDied(uint64_t) override {
        if(index>=kIgbSlots)return;
        if(auto* captain=findNearestCreature(igb::horde(g,me().instanceId)?igb::kNpcMuradin:igb::kNpcSaurfang,200.f))
            if(auto* ai=g.bindAI(*captain,players()))ai->setData(kActionClearSlot,index);
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(!boarder()||usedResolve||!healthBelowPctDamaged(25,damage))return;
        usedResolve=true;doCastSelf(kDesperateResolve,true);
    }
    void justEngagedWith(uint64_t) override {
        if(!leader())return;
        events.cancel(evBladestorm);events.cancel(evWoundingStrike);
        events.schedule(evBladestorm,urand(13000,18000));events.schedule(evWoundingStrike,urand(5000,10000));
    }
    /// The character's ship: the deck entry of the nearer ship creature within 70 yd, 0 for none.
    uint32_t shipOf(const LocalRealmPlayer& p) {
        uint32_t best=0;float bestD=70.f*70.f;
        for(const auto& m:g.npcs)if((m.entry==igb::kNpcSkybreaker||m.entry==igb::kNpcOrgrimsHammer)&&!m.dead&&m.instanceId==me().instanceId)
            if(const float d=distance2(m.x,m.y,m.z,p.x,p.y,p.z);d<bestD){bestD=d;best=m.deckTransportEntry;}
        return best;
    }
    /// Bladestorm (69652, hand-carried: its PERIODIC_TRIGGER_SPELL is refused by the profiles): 6 s, every second 69653 -
    /// WEAPON_PERCENT_DAMAGE 50 on the enemies within reach (TARGET_UNIT_SRC_AREA_ENEMY, no radius: the bounding radii).
    /// NOT kept: its mechanic immunities (aura 147) and the 263 aura.
    void tickBladestorm(uint32_t diff) {
        const uint32_t run=std::min(diff,bladestormMs);
        for(bladestormTickMs+=run;bladestormTickMs>=1000;bladestormTickMs-=1000) {
            const auto* def=g.content->npc(me().entry);if(!def)break;
            for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&withinMeleeRange(p->guid))
                g.soloUnscaledHit([&]{icc::carriedDamage(*this,*p,69653,1,uint32_t(std::min<uint64_t>(uint64_t(g.npcMeleeDamage(me(),g.npcWeaponRoll(me(),*def)))/2u,1000000u)));}); /* Solo-Balance: a share of health or an already scaled amount, never scaled again */
        }
        bladestormMs-=run;
    }
    /// TriggerBurningPitch: the 3-4 s cooldown, a random hull of the players' ship, the cast.
    void triggerBurningPitch() {
        if(pitchReadyMs||pitchCastMs)return;
        std::vector<uint64_t> hulls;
        for(const auto& m:g.npcs)if(m.entry==igb::kNpcHull&&!m.dead&&m.instanceId==me().instanceId&&m.deckTransportEntry==igb::playersShip(g,me().instanceId))hulls.push_back(m.guid);
        pitchReadyMs=urand(3000,4000);
        if(hulls.empty())return;
        pitchHull=hulls[urand(0,uint32_t(hulls.size()-1))];
        pitchCastMs=igb::horde(g,me().instanceId)?2500u:3000u; // 71335 / 71339
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        while(const uint32_t ev=events.execute()) {
            if(ev==evMove)moveToSlot();
            else if(ev==evExperience) { // BattleExperienceEvent
                static constexpr uint32_t kLevels[5]={0,71188,71193,71195,72525};
                static constexpr uint32_t kTimes[4]={100000,70000,60000,90000};
                if(level)removeAurasDueToSpell(kLevels[level]);
                ++level;doCastSelf(kLevels[level],true);
                if(level<(isHeroic()?4u:3u))events.schedule(evExperience,kTimes[level]);
            } else if(ev==evBladestorm){if(victim()&&!casting()){bladestormMs=6000;bladestormTickMs=0;}events.schedule(evBladestorm,urand(25000,30000));}
            else if(ev==evWoundingStrike){if(victim()&&!casting())doCastVictim(kWoundingStrike);events.schedule(evWoundingStrike,urand(7000,13000));}
        }
        pitchReadyMs=pitchReadyMs>diff?pitchReadyMs-diff:0;
        if(pitchCastMs) {
            if(pitchCastMs>diff)pitchCastMs-=diff;
            else{pitchCastMs=0;g.icecrownBurningPitch(me(),pitchHull);}
            return; // casting
        }
        if(belowZeroMs) {
            if(belowZeroMs>diff)belowZeroMs-=diff;
            else{belowZeroMs=0;g.icecrownBelowZero(me().instanceId);}
        }
        if(bossState(igb::kBossGunship)!=kLocalBossInProgress||me().npcReactState==0)return;
        if(rocketeer()) {
            artilleryMs=artilleryMs>diff?artilleryMs-diff:0;
            if(!artilleryMs&&!casting()){artilleryMs=9000;g.icecrownRocketArtillery(me());}
            return;
        }
        if(gunner()||boarder()) {
            if(checkMs<=diff) {
                checkMs=1000;anyValid=false;
                for(auto* p:players())if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&p->z<478.f&&
                    shipOf(*p)==igb::playersShip(g,me().instanceId)&&g.npcCanAttack(*p,me())){anyValid=true;addThreat(p->guid,1);}
            } else checkMs-=diff;
        }
        const bool hasVictim=updateVictim();
        if(bladestormMs){tickBladestorm(diff);return;}
        if(casting())return;
        if((gunner()||boarder())&&!anyValid){triggerBurningPitch();return;}
        if(!hasVictim)return;
        if(gunner()){if(attackReady()){doCastVictim(entry==36969?kShoot:kHurlAxe);me().attackTimer=2.f;}return;} // DoSpellAttackIfReady
        doMeleeAttackIfReady();
    }
};
