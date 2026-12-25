// vehicle quest scenes, included in LocalGameplay::Impl after local_possess.inc.
//
// kLocalVehicleScriptedAbility: a vehicle ability whose SpellScript the runtime ports (the kit ability's creditEntry is
// the script id below; tools/local_realm/patch_vehicle_catalog.py SCRIPTED_VEHICLE_ABILITIES).

// 1: Icefang's Flaming Arrow (54897, Going Bearback): TRIGGER_MISSILE at the aimed spot of 54798, a persistent
// PERIODIC_DUMMY area (10 yd, 5 s) whose spell_q12851_going_bearback AfterEffectApply makes a Frostworg (29358) or a
// Niffelem Frost Giant (29351) that is not already Ablaze (54683) cast its credit (58183 -> 29595, 58184 -> 29597,
// KILL_CREDIT2 at the vehicle's charmer), Immolation (54690) and Ablaze (MOD_FEAR on itself, 6 s) on itself.
// Here the aimed spot is the driver's target (or the hull's nearest such creature within the 80 yd range): the area
// lands there at once and catches the creatures standing in it (NOT reproduced: the patch's 5 s life - creatures that
// walk in later -, the missile's flight and Immolation's visual).
struct LocalVehicleScriptedArea { uint32_t script, entry, credit, marker, markerMs; float range, radius; };
static constexpr LocalVehicleScriptedArea kLocalVehicleScriptedAreas[] = {
    {1u, 29358u, 29595u, 54683u, 6000u, 80.f, 10.f},
    {1u, 29351u, 29597u, 54683u, 6000u, 80.f, 10.f},
};
static bool vehicleScriptedAreaEntry(uint32_t script, uint32_t entry) {
    return std::any_of(std::begin(kLocalVehicleScriptedAreas), std::end(kLocalVehicleScriptedAreas),
        [&](const auto& a){return a.script==script&&a.entry==entry;});
}
// 2: Soo-holu's Flurry of Claws (53032, spell_gen_flurry_of_claws): a PERIODIC_DUMMY on the hull (10 s, every 1 s) whose
// OnPeriodic takes Unit::SelectNearbyTarget(nullptr, 7) - a random unfriendly unit within 7 yd (object sizes included), not
// the hull's victim, in its line of sight - and, when it is a Frenzyheart Ravager (28078) or Hunter (28079), casts Flurry
// of Claws (53033: SCHOOL_DAMAGE at the target, physical) with BasePoints irand(1400, 2200) at it, fully triggered.
// Here the creatures alone are searched (no hostile character; the realm's vehicle damage reaches creatures), and the
// tick holds while the hull lives (an aura removal by a dispel is not reproduced).
// 3: the Water Terror's Crashing Wave (57652, spell_crashing_wave): EFFECT_1's nature SCHOOL_DAMAGE at
// TARGET_UNIT_CONE_ENEMY_24 (24 degrees, 40 yd) - OnHit doubles the damage at a unit under Water Terror Frost Nova
// (57668). EFFECT_0's DUMMY at the front spot does nothing; EFFECT_2's KNOCK_BACK in the 12 yd cone is NOT reproduced (a
// creature's knockback); the hit roll and the resistances are not rolled (the creature damage path's armor alone).
// 4.1548 4: the siege vehicles' Ram (no SpellScript; Spell.dbc's effects, patch_vehicle_catalog.py VEHICLE_RAMS):
//  - EFFECT_1 SCHOOL_DAMAGE (physical, BasePoints + 1 .. + DieSides) at TARGET_UNIT_CONE_ENEMY_104: Spell::
//    SelectImplicitConeTargets - the enemies within the effect radius (their combat reach added, as
//    WorldObjectSpellConeTargetCheck's IsWithinDist3d) inside the hull's 104 degree front arc (HasInArc), in line of sight;
//    the damage goes through the vehicle damage path (armor, the hull's Gear Scaling, the driver's kill credit);
//  - EFFECT_2 WMO_DAMAGE (Spell::EffectGameObjectDamage) at TARGET_DEST_CASTER_FRONT + TARGET_GAMEOBJECT_DEST_AREA: the
//    point the effect radius (at least the hull's combat reach) in front of the hull, every destructible building of the
//    battleground or of Wintergrasp within the radius there (the local building tables carry the spells: the
//    Wintergrasp, Strand of the Ancients and Isle of Conquest building damage rows) for the driver's team.
//    TARGET_GAMEOBJECT_CONE (108, Isle of Conquest's Demolishers): the buildings in the cone are taken as those within
//    half the radius of the point half the radius ahead (NOT the exact arc).
// NOT reproduced: EFFECT_0's KNOCK_BACK (a creature's knockback), MovePositionToFirstCollision's stop at a wall for
// the front point (the point lies the full distance ahead), the hit roll and resistances, enemy characters (the realm's
// vehicle damage reaches creatures, like the vehicle missiles), Ulduar's buildings (none is kept).
struct LocalVehicleRam { uint32_t spell, damageLow, damageHigh; float coneRadius, buildingRadius; bool buildingCone; };
static constexpr LocalVehicleRam kLocalVehicleRams[] = {
    {54107u, 3000u, 3000u, 13.f, 3.f, false},  // Wintergrasp Demolisher
    {54109u, 3000u, 3000u, 13.f, 5.f, false},  // Wintergrasp Siege Engine
    {60206u, 3000u, 3000u, 12.f, 3.f, false},  // Battleground Demolisher (Strand of the Ancients)
    {62308u, 19000u, 21000u, 18.f, 15.f, false}, // Salvaged Demolisher (Ulduar)
    {62345u, 22501u, 27501u, 18.f, 10.f, false}, // Salvaged Siege Engine (Ulduar)
    {67441u, 2000u, 2000u, 7.f, 7.f, true},    // Demolisher (Isle of Conquest)
    {67442u, 3000u, 3000u, 7.f, 7.f, true},    // Demolisher (1) (Isle of Conquest)
    {67796u, 3299u, 3701u, 13.f, 5.f, false},  // Siege Engine (Isle of Conquest)
    {67816u, 4713u, 5287u, 13.f, 5.f, false},  // Siege Engine (1) (Isle of Conquest)
};
static const LocalVehicleRam* localVehicleRam(uint32_t spell) {
    for(const auto& r:kLocalVehicleRams)if(r.spell==spell)return &r;
    return nullptr;
}
// 4.1586 5: the Iron Rune Construct's Rocket Jump (44498, Iron Rune Constructs and You: Rocket Jumping 11485): no
// SpellScript; the construct's SmartAI SPELLHIT row starts its jump path, whose fifth point casts the credit 44499
// (QUEST_COMPLETE 11485 at the master). RequiresSpellFocus 1479 is the focus the construct placed at its summon spot.
// 6: the Freed Proto-Drake's Ice Lance (55046, Cold Hearted 12856): a DUMMY at the aimed unit - npc_brunnhildar_prisoner
// boards the drake's free passenger seat (PortBrunnhildarPrisoner, PortFreedProtoDrake: local_creature_ports_quests.inc).
// 4.1591 7: the Wild Wyrm's bar (Thrusting Hodir's Spear 13003): the hull hears its own spell (PortWildWyrm).
// 4.1614 9: a vehicle bar spell that summons (SPELL_EFFECT_SUMMON, no SpellScript), the summoner casting it fully triggered:
//  - the Acherus Deathcharger's Call Salanar 52362: FORCE_CAST at TARGET_UNIT_MASTER (the rider casts) of 52363, which
//    summons Salanar the Horseman (28788, SummonProperties 490, 60 s) at TARGET_DEST_CASTER_FRONT 10 yd;
//  - the Eidolon Watcher's Bloody Meat 58562: summons Bloody Meat (31119, 20 s) at TARGET_DEST_DEST.
// The summon is the hull's timed summon (its SmartAI takes over). NOT kept: the rider as the summoner of 52363 (the hull
// stands in, at the rider's seat), TARGET_DEST_DEST's picked ground point (the aimed unit's position stands in, within
// the spell's 35 yd), MovePositionToFirstCollision for the front point.
// boardsRider: a SUMMON_CATEGORY_VEHICLE summon (Spell::EffectSummonType: the original caster - the rider, through
// the FORCE_CAST at TARGET_UNIT_MASTER - casts the ride at it): the Scarlet Cannon's (28833) Skeletal Gryphon Escape 52588
// force-casts 52589, which summons the Scourge Gryphon (28864, SummonProperties 161: category 4) at TARGET_DEST_CASTER_BACK
// (radius index 15: 3 yd); the rider leaves the cannon (Unit::_EnterVehicle's ExitVehicle) and rides the gryphon, whose
// SmartAI flies it home. NOT kept: the hull stands in as the summoner at the rider's seat; the gryphon's own timer (none:
// 300 s stand in so an abandoned gryphon goes).
struct LocalVehicleSummon { uint32_t spell, summonSpell, entry, durationMs; float distance, range; bool atTarget, boardsRider; };
static constexpr LocalVehicleSummon kLocalVehicleSummons[] = {
    {52362u, 52363u, 28788u, 60000u, 10.f, 0.f, false, false},
    {58562u, 58562u, 31119u, 20000u, 0.f, 35.f, true, false},
    {52588u, 52589u, 28864u, 300000u, -3.f, 0.f, false, true},
};
static const LocalVehicleSummon* localVehicleSummon(uint32_t spell) {
    for(const auto& r:kLocalVehicleSummons)if(r.spell==spell)return &r;
    return nullptr;
}
/// 4.1586 Vehicle::GetAvailableSeatCount / Unit::EnterVehicle(vehicle, -1) for a creature: the first empty seat that is
/// not the controlling one (no character and no creature rides it), or -1.
int vehicleFreePassengerSeat(const LocalRealmNpc& hull,const std::vector<LocalRealmPlayer*>& players) {
    for(uint8_t s=0;s<hull.vehicleSeatCount&&s<8;++s) {
        if(s==hull.vehicleControllerSeat)continue;
        const bool taken=std::any_of(players.begin(),players.end(),[&](const LocalRealmPlayer* p){return p&&p->vehicleGuid==hull.guid&&p->vehicleSeat==s;})||
            std::any_of(vehicleRiders.begin(),vehicleRiders.end(),[&](const VehicleRider& r){if(r.vehicle!=hull.guid||r.seat!=s)return false;const auto* m=npc(r.rider);return m&&!m->dead;});
        if(!taken)return s;
    }
    return -1;
}
/// 4.1586 Unit::EnterVehicle of a creature into `seat` (a passenger at the seat's attachment point; updateVehicleRiders
/// carries it) and Unit::ExitVehicle (it stays where it was).
void vehicleBoardCreature(LocalRealmNpc& hull,LocalRealmNpc& rider,uint8_t seat) {
    std::erase_if(vehicleRiders,[&](const VehicleRider& r){return r.rider==rider.guid||(r.vehicle==hull.guid&&r.seat==seat);});
    const auto& at=hull.vehicleSeatOffsets[seat<8?seat:0];
    vehicleRiders.push_back({hull.guid,rider.guid,seat,false,at[0],at[1],at[2]});
    npcMoveIdle(rider);
}
void vehicleUnboardCreature(uint64_t rider){std::erase_if(vehicleRiders,[&](const VehicleRider& r){return r.rider==rider;});}
bool npcRidesVehicle(uint64_t rider) const {return std::any_of(vehicleRiders.begin(),vehicleRiders.end(),[&](const VehicleRider& r){return r.rider==rider;});}
uint64_t vehicleCreatureInSeat(uint64_t hull,uint8_t seat) const {
    for(const auto& r:vehicleRiders)if(r.vehicle==hull&&r.seat==seat)return r.rider;
    return 0;
}
struct LocalVehicleFlurry { uint64_t hull=0, driver=0; uint32_t remainingMs=0, tickMs=0; };
std::vector<LocalVehicleFlurry> vehicleFlurries;
static constexpr uint32_t kLocalFlurryOfClaws=53032u, kLocalFlurryOfClawsDamage=53033u, kLocalCrashingWave=57652u, kLocalWaterTerrorFrostNova=57668u;
bool vehicleScriptEnemy(const LocalRealmNpc& hull, const LocalRealmPlayer* driver, const LocalRealmNpc& m) {
    return &m!=&hull&&!m.dead&&m.health&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==hull.mapId&&m.instanceId==hull.instanceId&&
           (!driver||localPhaseVisible(driver->phaseMask,m.requiredPhaseMask,m.excludedPhaseMask))&&
           (npcsCanFight(hull,m)||(driver&&npcCanAttack(*driver,m)));
}
void tickVehicleFlurries(uint32_t elapsedMs, const std::vector<LocalRealmPlayer*>& players) {
    std::vector<std::pair<uint64_t,uint64_t>> due;
    for(auto& f:vehicleFlurries)for(uint32_t rest=std::min(elapsedMs,f.remainingMs);rest;) {
        const auto step=std::min(rest,f.tickMs);rest-=step;f.tickMs-=step;f.remainingMs-=step;
        if(!f.tickMs){due.emplace_back(f.hull,f.driver);f.tickMs=1000;}
    }
    std::erase_if(vehicleFlurries,[&](const LocalVehicleFlurry& f){const auto* h=npc(f.hull);return !f.remainingMs||!h||h->dead;});
    for(const auto& [hullGuid,driverGuid]:due) {
        auto* hull=npc(hullGuid);if(!hull||hull->dead)continue;
        const auto* driver=player(driverGuid,players);
        std::vector<uint64_t> near;
        for(const auto& m:npcs)if(vehicleScriptEnemy(*hull,driver,m)&&m.guid!=hull->targetGuid) {
            const float r=7.f+localCreatureCombatReach(content->npc(m.entry))+localCreatureCombatReach(content->npc(hull->entry));
            if(distance2(hull->x,hull->y,hull->z,m.x,m.y,m.z)<=r*r&&collision.isInLineOfSight(hull->mapId,hull->x,hull->y,hull->z+2,m.x,m.y,m.z+2,false))near.push_back(m.guid);
        }
        if(near.empty())continue;
        std::sort(near.begin(),near.end());
        auto* m=npc(near[near.size()>1?meleeRoll(uint32_t(near.size()-1)):0]);
        if(!m||(m->entry!=28078u&&m->entry!=28079u))continue;
        const uint32_t amount=1400u+meleeRoll(800u);
        if(!m->lootOwner&&driver)m->lootOwner=driver->guid;
        damageNpcByNpc(*m,*hull,amount,LocalMeleeOutcome::Hit,players,kLocalFlurryOfClawsDamage,1);
        LOG_INFO("[LOCAL_VEHICLE] flurry of claws hull=",hullGuid," npc=",m->guid," amount=",amount);
    }
}
// 8 (4.1598): the Pilgrim's Bounty chairs (npc_pilgrims_bounty_chair, seated on the Bountiful Table 32823 by its
// accessories). Each chair carries Can Eat <its own dish> (creature_template_addon 61801 / 61800 / 61799 / 61798 /
// 61802). Pass The <dish> (spell_pilgrims_bounty_pass_generic, a DUMMY at the aimed chair): the visual throw at that
// chair, whose hit gives it Store <dish> (one stack per pass) and Can Eat <dish>. Feast On <dish>
// (spell_pilgrims_bounty_feast_on_generic, a DUMMY at the caster, which needs Can Eat <dish>): the chair's SpellHit takes
// one Store stack (the last removes Can Eat - npc_pilgrims_bounty_chair::DoAction), and the rider gets one stack of
// <dish> (61842 / 61843 / 61845 / 61841 / 61844); at five stacks Well Fed, and once all five dishes stand at five the
// stacks go and Spirit of Sharing (61849: KILL_CREDIT 34806, The Spirit of Sharing 14064 / 14065) lands.
// NOT reproduced: the throw and plate visuals (the Sturdy Plates 32839 a chair seats on the Plate Holder), the chair
// turning to its plate, the passing achievement spells, the Well Fed buffs (65410-65416) and the stacks' 10 minute
// life (they last until the character logs off or is credited).
struct LocalPilgrimsBountyDish { uint32_t chair, pass, feast; };
static constexpr LocalPilgrimsBountyDish kLocalPilgrimsBountyDishes[5]={
    {34812u,66250u,61784u}, // turkey
    {34819u,66259u,61788u}, // stuffing
    {34822u,66260u,61787u}, // pie
    {34823u,66261u,61785u}, // cranberries
    {34824u,66262u,61786u}, // sweet potatoes
};
static constexpr uint32_t kLocalPilgrimsBountyCredit=34806u; // Spirit of Sharing 61849's KILL_CREDIT
static constexpr uint8_t kLocalPilgrimsBountyStoreCap=5u;    // Store <dish>'s StackAmount
static constexpr uint8_t kLocalPilgrimsBountyFeastCap=5u;    // <dish> on the character: StackAmount 5
// P15 spell_pilgrims_bounty_serve_generic: A Serving of <dish> (61804-61808, the Store auras: SpellDuration 5, 300 s, each
// stack refreshing it) - OnEffectRemove of its DUMMY, the expiry as much as the last stack, calls the chair's
// DoAction(store), which removes Can Eat <dish> (npc_pilgrims_bounty_chair). storeEndsMs: the authority clock at the expiry.
static constexpr uint32_t kLocalPilgrimsBountyStoreMs=300000u;
struct LocalPilgrimsBountyChair { uint8_t canEat=0; std::array<uint8_t,5> store{}; std::array<uint64_t,5> storeEndsMs{}; };
// P15 the stores whose aura ran out: the stacks go and Can Eat <dish> with them (serve_generic's DoAction).
void pilgrimsBountyExpireStores(LocalPilgrimsBountyChair& chair) {
    for(int dish=0;dish<5;++dish)if(chair.store[dish]&&authorityClockMs>=chair.storeEndsMs[dish]) {
        chair.store[dish]=0;chair.canEat&=uint8_t(~(1u<<dish));
        LOG_INFO("[LOCAL_VEHICLE] pilgrims bounty store expired dish=",dish);
    }
}
std::unordered_map<uint64_t,LocalPilgrimsBountyChair> pilgrimsBountyChairs;
std::unordered_map<uint64_t,std::array<uint8_t,5>> pilgrimsBountyFeasts;
static int pilgrimsBountyDish(uint32_t spell,bool feast) {
    for(int i=0;i<5;++i)if((feast?kLocalPilgrimsBountyDishes[i].feast:kLocalPilgrimsBountyDishes[i].pass)==spell)return i;
    return -1;
}
static int pilgrimsBountyChairDish(uint32_t entry) {
    for(int i=0;i<5;++i)if(kLocalPilgrimsBountyDishes[i].chair==entry)return i;
    return -1;
}
LocalPilgrimsBountyChair& pilgrimsBountyChair(const LocalRealmNpc& chair) {
    auto [it,fresh]=pilgrimsBountyChairs.try_emplace(chair.guid);
    if(fresh)if(const int own=pilgrimsBountyChairDish(chair.entry);own>=0)it->second.canEat=uint8_t(1u<<own); // the addon aura
    return it->second;
}
// P15 npc_pilgrims_bounty_chair::UpdateAI's plate and npc_pilgrims_bounty_plate: 1 s after a chair sits at the Bountiful
// Table it summons a Sturdy Plate (32839) and seats it on the table's Plate Holder (32840, its seat 6) in the chair's own
// seat number; a pass aimed at the plate (its SpellHit of the visual throw) is the plate's chair's (owner->DoAction): the
// chair's Store <dish> and Can Eat <dish>. A plate whose chair is gone leaves.
// Deviations: the plate rides halfway between the table's centre and its chair (the Plate Holder's seat attachment points
// are VehicleSeat.dbc client data the realm does not read); the plate's dish visual auras (SPELL_PLATE_*) are not kept.
static constexpr uint32_t kLocalPilgrimsBountyTable=32823u,kLocalPilgrimsBountyPlateHolder=32840u,kLocalPilgrimsBountyPlate=32839u;
std::unordered_map<uint64_t,uint64_t> pilgrimsBountyPlates; // chair -> its plate
std::unordered_map<uint64_t,double> pilgrimsBountyPlateAt;  // chair -> when its plate comes (timerSpawnPlate's 1 s)
void updatePilgrimsBountyPlates(const std::vector<LocalRealmPlayer*>& players) {
    for(auto it=pilgrimsBountyPlates.begin();it!=pilgrimsBountyPlates.end();) {
        const auto* chair=npc(it->first);
        if(chair&&!chair->dead&&!chair->npcDespawned&&!chair->npcUnsummoned){++it;continue;}
        if(auto* plate=npc(it->second);plate&&!plate->npcUnsummoned&&!plate->npcDespawned)npcUnsummon(*plate,players);
        it=pilgrimsBountyPlates.erase(it);
    }
    std::vector<VehicleRider> seats;
    for(const auto& r:vehicleRiders) {
        const auto* table=npc(r.vehicle);const auto* chair=npc(r.rider);
        if(!table||!chair||table->entry!=kLocalPilgrimsBountyTable||pilgrimsBountyChairDish(chair->entry)<0||pilgrimsBountyPlates.count(chair->guid))continue;
        auto [at,fresh]=pilgrimsBountyPlateAt.try_emplace(chair->guid,now+1.0);
        if(now<at->second)continue;
        seats.push_back(r);
    }
    for(const auto& r:seats) {
        uint64_t holderGuid=0;
        for(const auto& h:vehicleRiders)if(h.vehicle==r.vehicle&&h.seat==6)if(const auto* m=npc(h.rider);m&&m->entry==kLocalPilgrimsBountyPlateHolder)holderGuid=h.rider;
        auto* holder=holderGuid?npc(holderGuid):nullptr;
        if(!holder)continue;
        const uint64_t chairGuid=r.rider;
        auto* plate=npcSummonAt(holder->mapId,holder->instanceId,chairGuid,kLocalPilgrimsBountyPlate,holder->x,holder->y,holder->z,holder->orientation,
                                kLocalSummonManual,0,0,players);
        if(!plate)continue;
        pilgrimsBountyPlateAt.erase(chairGuid);
        pilgrimsBountyPlates[chairGuid]=plate->guid;
        vehicleRiders.push_back({holderGuid,plate->guid,r.seat,false,r.x*0.5f,r.y*0.5f,r.z}); // EnterVehicle(plateHolder, seat)
        LOG_INFO("[LOCAL_VEHICLE] pilgrims bounty plate chair=",chairGuid," plate=",plate->guid," seat=",unsigned(r.seat));
    }
}
/// Script 8: 0 used, 1 refused (no chair in reach, or nothing to eat).
int pilgrimsBountyChairCast(LocalRealmPlayer& p,LocalRealmNpc& hull,uint32_t spell,uint64_t aimedGuid) {
    std::erase_if(pilgrimsBountyChairs,[&](const auto& e){const auto* m=npc(e.first);return !m||m->dead||m->npcUnsummoned||m->npcDespawned;});
    if(const int dish=pilgrimsBountyDish(spell,false);dish>=0) {
        // 66250..66262: TARGET_UNIT_TARGET_ANY, range index 34 (25 yd) - the aimed chair (a chair of the same entry as the
        // caster's own summoner is skipped by the script; here the chair itself).
        auto* aimed=aimedGuid?npc(aimedGuid):nullptr;
        // P15 npc_pilgrims_bounty_plate::SpellHit: a pass at a Sturdy Plate is its chair's.
        if(aimed&&aimed->entry==kLocalPilgrimsBountyPlate)
            for(const auto& [chairGuid,plateGuid]:pilgrimsBountyPlates)if(plateGuid==aimed->guid){aimed=npc(chairGuid);break;}
        if(!aimed||aimed->guid==hull.guid||aimed->dead||pilgrimsBountyChairDish(aimed->entry)<0||aimed->mapId!=hull.mapId||
           aimed->instanceId!=hull.instanceId||distance2(hull.x,hull.y,hull.z,aimed->x,aimed->y,aimed->z)>25.f*25.f)return 1;
        auto& target=pilgrimsBountyChair(*aimed);
        pilgrimsBountyExpireStores(target); // P15
        target.store[dish]=uint8_t(std::min<int>(kLocalPilgrimsBountyStoreCap,target.store[dish]+1)); // Store <dish>
        target.storeEndsMs[dish]=authorityClockMs+kLocalPilgrimsBountyStoreMs; // P15 the stack refreshes the aura's 300 s
        target.canEat|=uint8_t(1u<<dish);                                                            // Can Eat <dish>
        LOG_INFO("[LOCAL_VEHICLE] pilgrims bounty pass chair=",hull.guid," to=",aimed->guid," dish=",dish," store=",unsigned(target.store[dish]));
        return 0;
    }
    const int dish=pilgrimsBountyDish(spell,true);
    if(dish<0)return 1;
    auto& chair=pilgrimsBountyChair(hull);
    pilgrimsBountyExpireStores(chair); // P15
    if(!(chair.canEat>>dish&1u))return 1; // CasterAuraSpell Can Eat <dish>
    if(chair.store[dish]&&!--chair.store[dish])chair.canEat&=uint8_t(~(1u<<dish)); // the last Store stack ends Can Eat
    auto& stacks=pilgrimsBountyFeasts[p.guid];
    stacks[dish]=uint8_t(std::min<int>(kLocalPilgrimsBountyFeastCap,stacks[dish]+1));
    LOG_INFO("[LOCAL_VEHICLE] pilgrims bounty feast chair=",hull.guid," player=",p.guid," dish=",dish," stacks=",unsigned(stacks[dish]));
    if(stacks[dish]>=5&&std::all_of(stacks.begin(),stacks.end(),[](uint8_t s){return s>=5;})) {
        stacks={};                                    // RemoveAurasDueToSpell of the five dishes
        npcKillCredit(p,kLocalPilgrimsBountyCredit);  // Spirit of Sharing 61849
        LOG_INFO("[LOCAL_VEHICLE] pilgrims bounty spirit of sharing player=",p.guid);
    }
    return 0;
}
// 4.1663 10: the vehicle area strikes the generic ability path refused for their shape - SCHOOL_DAMAGE at
// TARGET_UNIT_SRC_AREA_ENEMY / _ENTRY (the conditions' entries) around the hull, after a forward leap
// (JUMP_DEST / CHARGE_DEST at TARGET_DEST_CASTER_FRONT, the effect's radius ahead, the ground there) or in the cone
// in front of it (TARGET_UNIT_CONE_ENEMY_24 / _104: Spell::SelectImplicitConeTargets' M_PI / 2 arc). The roll is
// BasePoints + 1 .. + DieSides, physical school taken through the armour (damageNpcByVehicle). `aura` is an
// unscripted marker aura the impact leaves on each victim (Trample's 52607 Tampered, read by the Disciple of
// Mam'toth's death row's condition: the Wooly Justice credit), `building` the WMO_DAMAGE spell at the front point.
//  Furious Charge 52311 (Lightning-Charged Horse 28116): JUMP_DEST 16 yd ahead, then 52305 (UNIT_DEST_AREA_ENTRY,
//    10 yd, conditions: Sparktouched Warrior 28111 / Oracle 28112) at the landing point.
//  Trample 52603 (Enraged Mammoth 28851): 10 yd around the hull, conditions: Disciple of Mam'toth 28861; and 52607.
//  Mammoth Trample 46317 (25743), Trample 48783 (27409, nature): 10 yd around the hull, any enemy.
//  Steam Rush 62346 / 67797 (the Ulduar and Isle of Conquest siege engines): its trigger (62355 / 67798) at the start
//    point - the 40 yd cone's damage and 67798's WMO_DAMAGE at the point 25 yd ahead (kLocalIcBuildingDamage) -,
//    then CHARGE_DEST 35 yd ahead.
//  P14 Nergeld's (30403) Punch 56746: 3 yd around the hull, Stomp 56747: 15 yd around the point 15 yd ahead and its unconditioned
//    1 s MOD_STUN on the enemies there (stunMs) - their damage at the conditions' Vargul Assailant 30471, Grimmr Hound 30432 and
//    Dr. Terrible 30404.
// NOT reproduced: the knockbacks (52305, 62355 / 67798), Trample 48783's snare and attack speed auras, the leap's arc
// (the hull lands at once), characters among the victims (the creature list only, as the Rams), 62355's WMO_DAMAGE
// (no destructible building in Ulduar's siege area), Stomp's stun on the hull's own friends in the radius (the enemies alone).
struct LocalVehicleAreaStrike { uint32_t spell, impact; float leap, radius, coneHalf; uint32_t damageBase, dieSides; uint8_t school;
                                uint32_t aura, building; std::array<uint32_t,3> entries; bool leapAfter;
                                float front; // 4.1720 (rows without it: 0) the impact point this far ahead (TARGET_DEST_CASTER_FRONT, no leap)
                                uint32_t stunMs; // P14 (rows without it: 0) a MOD_STUN on every enemy in the radius
                                uint16_t weaponPct; // P14 (rows without it: 0) WEAPON_PERCENT_DAMAGE: the hull's weapon roll x this % instead
                                bool stunHit; // P14 the stun on the struck creatures alone (the conditions limit every effect)
                                bool heardOnly; }; // P14 no damage: the struck creatures hear the spell (a DUMMY)
static constexpr LocalVehicleAreaStrike kLocalVehicleAreaStrikes[] = {
    {52311u,52305u,16.f,10.f,0.f,4274u,451u,1u,0u,0u,{28111u,28112u},false},
    {52603u,52603u,0.f,10.f,0.f,4374u,1251u,1u,52607u,0u,{28861u,0u},false},
    {46317u,46317u,0.f,10.f,0.f,5265u,2469u,1u,0u,0u,{0u,0u},false},
    {48783u,48783u,0.f,10.f,0.f,34u,5u,8u,0u,0u,{0u,0u},false},
    {62346u,62355u,35.f,40.f,3.14159265f/4.f,28500u,3001u,1u,0u,0u,{0u,0u},true},
    {67797u,67798u,35.f,40.f,3.14159265f/4.f,4712u,575u,1u,0u,67798u,{0u,0u},true},
    // Gymer's Smash 55426 (The Storm King's Vengeance 12919): 5363-7637 physical, 12 yd around the point 12 yd
    // ahead (the effect radius is TARGET_DEST_CASTER_FRONT's distance), any enemy.
    {55426u,55426u,0.f,12.f,0.f,5362u,2275u,1u,0u,0u,{0u,0u},false,12.f},
    // P14 Nergeld's Punch 56746 (6660-7740 physical, 3 yd at the hull) and Stomp 56747 (5941-8459 physical, 15 yd around the point
    // 15 yd ahead, 1 s stun) at the conditions' entries.
    {56746u,56746u,0.f,3.f,0.f,6659u,1081u,1u,0u,0u,{30471u,30432u,30404u},false,0.f,0u},
    {56747u,56747u,0.f,15.f,0.f,5940u,2519u,1u,0u,0u,{30471u,30432u,30404u},false,15.f,1000u},
    // P14 Kartak the Abominable (28116, Kartak's Rampage 12703), at the conditions' Sparktouched Warrior 28111 / Oracle 28112: Head
    // Smash 52316 - WEAPON_PERCENT_DAMAGE 145 % in TARGET_UNIT_CONE_ENEMY_24 (15 yd; SelectImplicitConeTargets' 24 degree arc, no
    // spell_cone row); Violent Crash 52271 (0.5 s cast) - 9100-10900 physical and MOD_STUN 4 s at TARGET_DEST_CASTER +
    // TARGET_UNIT_DEST_AREA_ENTRY, 10 yd. NOT reproduced: their KNOCK_BACKs.
    {52316u,52316u,0.f,15.f,3.14159265f*12.f/180.f,0u,0u,1u,0u,0u,{28111u,28112u,0u},false,0.f,0u,145u,false,false},
    {52271u,52271u,0.f,10.f,0.f,9099u,1801u,1u,0u,0u,{28111u,28112u,0u},false,0.f,4000u,0u,true,false},
    // P14 the Njorndar Proto-Drake's (30564, Vile Like Fire! 13071) Strafe Jotunheim Building 7769: a DUMMY at TARGET_UNIT_CONE_ENTRY
    // (80 yd, the default 60 degree arc) on the condition's Vile Like Fire! Kill Credit Bunny 30576 - its SmartAI SPELLHIT gives the
    // invoker the kill credit. NOT reproduced: the 80 yd/s missile's flight (the bunnies hear it at once).
    {7769u,7769u,0.f,80.f,3.14159265f/6.f,0u,0u,1u,0u,0u,{30576u,0u,0u},false,0.f,0u,0u,false,true},
    // P15 Changing the Wind's Course 13058: Stormhoof's (30388) Storm Call 56897 - PERSISTENT_AREA_AURA of PERIODIC_DAMAGE 2200 nature every
    // second for 5 s at TARGET_SRC_CASTER, the enemies within 10 yd (SpellRadius 13). GERATEN: the five ticks (11000) land at once on the
    // enemies within 10 yd of the hull when it is cast (the ground aura follows no one).
    {56897u,56897u,0.f,10.f,0.f,10999u,1u,8u,0u,0u,{0u,0u,0u},false,0.f,0u,0u,false,false},
};
static const LocalVehicleAreaStrike* localVehicleAreaStrike(uint32_t spell) {
    for(const auto& a:kLocalVehicleAreaStrikes)if(a.spell==spell)return &a;
    return nullptr;
}
// 4.1663 11: the vehicle charges - CHARGE at the aimed unit (TARGET_UNIT_TARGET_ENEMY / _ANY, the SpellRange.dbc
// band), the hull stopping at the victim's reach, then the spell's own SCHOOL_DAMAGE (BasePoints + 1 .. + DieSides) and
// its MOD_STUN (MECHANIC_STUN, the duration index; DIMINISHING_CONTROLLED_STUN as Gnaw's) at the victim.
//  Mammoth Charge 46315 (25743): 5-30 yd, 2647..2953, 3 s. Charge 51756 (28468) / 54460 (29918, 30174): 8-25 yd, 3 s.
//  Rushing Charge 52601 (Enraged Mammoth 28851): 5-45 yd, 1 s.
// NOT reproduced: the charge's travel (the hull arrives at once) and the target-any charge at a friendly unit.
struct LocalVehicleCharge { uint32_t spell; float minRange, maxRange; uint32_t damageBase, dieSides, stunMs; };
static constexpr LocalVehicleCharge kLocalVehicleCharges[] = {
    {46315u,5.f,30.f,2646u,307u,3000u},
    {51756u,8.f,25.f,0u,0u,3000u},
    {52601u,5.f,45.f,0u,0u,1000u},
    {54460u,8.f,25.f,0u,0u,3000u},
};
static const LocalVehicleCharge* localVehicleCharge(uint32_t spell) {
    for(const auto& c:kLocalVehicleCharges)if(c.spell==spell)return &c;
    return nullptr;
}
/// 4.1663 the hull (and its riders) placed at once at (x, y): the ground there, short of the first obstacle in 2 yd steps.
void vehicleLeapTo(LocalRealmNpc& hull,float x,float y,const std::vector<LocalRealmPlayer*>& players) {
    const float sx=hull.x,sy=hull.y,sz=hull.z;
    float dx=x-sx,dy=y-sy;const float total=std::sqrt(dx*dx+dy*dy);
    if(total<.5f)return;
    dx/=total;dy/=total;
    float tx=sx,ty=sy,tz=sz;
    for(float d=total;d>=.5f;d-=2.f) {
        const float cx=sx+dx*d,cy=sy+dy*d,cz=groundZOr(hull.mapId,cx,cy,sz+5.f,sz);
        if(collision.isInLineOfSight(hull.mapId,sx,sy,sz+2.f,cx,cy,cz+2.f,false)){tx=cx;ty=cy;tz=cz;break;}
    }
    if(tx==sx&&ty==sy)return;
    hull.orientation=std::atan2(dy,dx);hull.x=tx;hull.y=ty;hull.z=tz;
    for(auto* r:players)if(r&&r->vehicleGuid==hull.guid) {
        const auto pos=localVehicleSeatPosition(hull,r->vehicleSeat);r->x=pos[0];r->y=pos[1];r->z=pos[2];r->orientation=hull.orientation;
        ++r->positionRevision;finishLocalTeleport(*r,*content);
    }
}
/// 4.1663 MOD_STUN from a vehicle ability at a creature (MECHANIC_STUN immunity, DIMINISHING_CONTROLLED_STUN).
void vehicleStunNpc(LocalRealmNpc& n,const LocalRealmNpc& hull,uint32_t spell,uint32_t ms) {
    const auto* def=content->npc(n.entry);
    if(!def||n.dead||n.transportEntry||((def->immuneMechanicsMask>>12)&1u)||!ms)return;
    LocalSpellDefinition stun;stun.id=spell;stun.controlProfile=1;stun.durationMs=ms;
    const auto group=localDiminishingGroupForSpell(stun,false);
    const auto level=localDiminishingRead(n,group,authorityClockMs);
    if(group!=LocalDiminishingGroup::None&&localDiminishingGroupType(group)==LocalDiminishingType::All)localDiminishingIncrement(n,group,authorityClockMs);
    const auto durationMs=uint32_t(float(ms)*localDiminishingMultiplier(group,level,false,false));
    if(!durationMs)return;
    auto held=std::find_if(n.controls.begin(),n.controls.end(),[&](const LocalNpcControl& a){return a.spellId==spell&&a.casterGuid==hull.guid;});
    if(held==n.controls.end()&&n.controls.size()>=kLocalMaxNpcControls)return;
    LocalNpcControl a{spell,durationMs,hull.guid,0,uint8_t(LocalNpcControlKind::Stun)};
    if(held!=n.controls.end())*held=a;else n.controls.push_back(a);
    localDiminishingApply(n,group,true,authorityClockMs);
    if(n.npcCastingSpellId)npcCancelChannelOrCast(n); // Unit::SetStunned: CastStop
}
// P14 22: the devours - a SCRIPT_EFFECT at TARGET_UNIT_NEARBY_ENTRY whose SpellScript makes the creature hit ride the hull and
// puts a periodic aura between them:
//  - Devour Ghoul 50430 (the Wyrmrest Vanquisher 27996, On Ruby Wings; spell_dragonblight_devour_ghoul): a Wastes Scavenger
//    28005 (the implicit-target condition) within 5 yd casts Devour Ghoul 50437 (CONTROL_VEHICLE, amount 0: the first free
//    seat) at the hull, the hull casts 50432 at it (PERIODIC_DAMAGE 20000 physical every 2250 ms for 2500 ms: one tick).
//    spell_dragonblight_devour_ghoul_periodic's OnRemove: at the expiry the hull casts Nourishment 50443 (HEAL_PCT 51-99 %
//    and ENERGIZE 33001-47000 mana at the Vanquisher - P14 the mana Flame Fury spends, for a mana kit); whatever ends it,
//    the scavenger leaves the seat and is unsummoned 2 s later.
//  - Devour Humanoid 53110 (the Frostbrood Vanquisher 28670, An End To All Things...; spell_q12779_an_end_to_all_things):
//    CheckCast wants a Hearthglen 29102 or Tirisfal Crusader 29103 alive within 15 yd; the crusader hit casts 53111 at the
//    hull (CONTROL_VEHICLE seat 1, a PERIODIC_HEALTH_FUNNEL of 2626-3376 a second for 10 s: the crusader loses it, never its
//    last point - HandlePeriodicHealthFunnelAuraTick -, the hull heals twice it, the effect's multiplier 2).
//    spell_q12779_an_end_to_all_things_devour_aura: at the expiry Unit::Kill(hull, crusader) - the driver's kill (the
//    crusaders' KillCredit 29150).
// The damage and the kill go through the vehicle damage path (the driver's credit and tap). NOT reproduced: 53111's OBS_MOD_POWER, the crusader's AttackStart at the hull; a run ends with the hull's
// death (the rider leaves its seat), and a kill at the expiry needs the driver still in the realm.
struct LocalVehicleDevour { uint32_t spell, entryA, entryB, aura; float range; uint32_t durationMs, tickMs, damageLow, damageHigh,
                            funnelGainPct; bool killAtExpire; uint32_t expireSpell, expireHealPctLow, expireHealPctHigh, despawnMs,
                            expireManaLow, expireManaHigh; };
static constexpr LocalVehicleDevour kLocalVehicleDevours[] = {
    {50430u, 28005u, 0u, 50432u, 5.f, 2500u, 2250u, 20000u, 20000u, 0u, false, 50443u, 51u, 99u, 2000u, 33001u, 47000u},
    {53110u, 29102u, 29103u, 53111u, 15.f, 10000u, 1000u, 2626u, 3376u, 200u, true, 0u, 0u, 0u, 0u, 0u, 0u},
};
static const LocalVehicleDevour* localVehicleDevour(uint32_t spell) {
    for(const auto& d:kLocalVehicleDevours)if(d.spell==spell)return &d;
    return nullptr;
}
struct LocalVehicleDevourRun { uint64_t hull=0, rider=0, driver=0; uint32_t spell=0, remainingMs=0, nextMs=0; };
std::vector<LocalVehicleDevourRun> vehicleDevours;
void tickVehicleDevours(uint32_t elapsedMs, const std::vector<LocalRealmPlayer*>& players) {
    std::vector<std::pair<size_t,bool>> due; // (run, expired)
    for(size_t i=0;i<vehicleDevours.size();++i) {
        auto& d=vehicleDevours[i];
        for(uint32_t rest=std::min(elapsedMs,d.remainingMs);rest;) {
            const auto step=std::min(rest,d.nextMs);rest-=step;d.nextMs-=step;d.remainingMs-=step;
            if(!d.nextMs){due.emplace_back(i,false);d.nextMs=localVehicleDevour(d.spell)->tickMs;}
        }
        if(!d.remainingMs)due.emplace_back(i,true);
    }
    for(const auto& [i,expired]:due) {
        const auto run=vehicleDevours[i];
        const auto* row=localVehicleDevour(run.spell);
        auto* hull=npc(run.hull);auto* rider=npc(run.rider);
        if(!hull||hull->dead||!rider||rider->dead)continue;
        auto* driver=player(run.driver,players);
        if(!expired) {
            if(row->funnelGainPct) { // the crusader donates, never its last point; the hull takes the gain
                const uint32_t rolled=row->damageLow+(row->damageHigh>row->damageLow?meleeRoll(row->damageHigh-row->damageLow):0u);
                const uint32_t donated=std::min(rolled,rider->health>1?rider->health-1:0u);
                if(!donated)continue;
                rider->health-=donated;
                LocalSpellDefinition healDef;healDef.id=row->aura;healDef.schoolMask=1;
                npcEntryHealCreature(rider->guid,*hull,healDef,uint32_t(uint64_t(donated)*row->funnelGainPct/100u),players);
            } else if(driver) {
                damageNpcByVehicle(*rider,*hull,*driver,row->damageLow,row->aura,kLocalVehiclePhysicalSchool,players);
            }
            continue;
        }
        if(row->killAtExpire&&driver)damageNpcByVehicle(*rider,*hull,*driver,rider->health,row->aura,0x20u,players); // Unit::Kill
        if(row->expireSpell&&(hull=npc(run.hull))&&!hull->dead&&hull->maxHealth) {
            const uint32_t pct=row->expireHealPctLow+meleeRoll(row->expireHealPctHigh-row->expireHealPctLow);
            LocalSpellDefinition healDef;healDef.id=row->expireSpell;healDef.schoolMask=1;
            npcEntryHealCreature(hull->guid,*hull,healDef,uint32_t(uint64_t(hull->maxHealth)*pct/100u),players);
            const auto* kit=(hull=npc(run.hull))&&row->expireManaHigh?content->vehicleKitFor(hull->vehicleId,localVehicleBarEntry(*hull)):nullptr;
            if(kit&&kit->powerType==LocalVehiclePowerType::Mana) // ENERGIZE (POWER_MANA) up to the kit's maximum
                hull->vehiclePower=std::min(kit->maxPower,hull->vehiclePower+row->expireManaLow+meleeRoll(row->expireManaHigh-row->expireManaLow));
        }
    }
    std::erase_if(vehicleDevours,[&](const LocalVehicleDevourRun& d){
        const auto* hull=npc(d.hull);auto* rider=npc(d.rider);
        if(d.remainingMs&&hull&&!hull->dead&&rider&&!rider->dead)return false;
        vehicleUnboardCreature(d.rider); // the aura's end: the rider leaves its seat
        const auto* row=localVehicleDevour(d.spell);
        if(rider&&!rider->dead&&row->despawnMs&&!rider->npcDespawnPending){rider->npcDespawnPending=true;rider->npcDespawnDelayMs=row->despawnMs;}
        LOG_INFO("[LOCAL_VEHICLE] devour end hull=",d.hull," rider=",d.rider," spell=",d.spell," dead=",rider&&rider->dead?1:0);
        return true;
    });
}
// P14 23: the channeled cones (kLocalVehicleChannels) - a SPELL_ATTR1_CHANNELED_1 spell whose PERIODIC_DAMAGE lands on the
// creatures TARGET_UNIT_CONE_ENTRY picks when its cast bar ends (Spell::SelectImplicitConeTargets: the default 60 degree cone,
// HasInArc's half each side; the effect radius, the target's combat reach added; the implicit-target condition's entry; line
// of sight), the amount rolled once per target (AuraEffect::CalculateAmount), a tick every amplitude for the duration.
// The channel ends early - and its auras with it (Spell::cancel -> the channeled auras' removal) - when the hull moves or
// turns (ChannelInterruptFlags AURA_INTERRUPT_FLAG_MOVE), is stunned or dies, or its driver leaves it.
//  - Flame Fury 50348 (the Wyrmrest Vanquisher 27996, On Ruby Wings): 1.7 s cast, then 4376-5626 fire a second for 8 s on
//    the Wastes Scavengers 28005 within 40 yd ahead. spell_dragonblight_flame_fury's OnRemove (a random Flame Fury
//    50351-50357 SUMMON_OBJECT_WILD at a scavenger dead at the expiry: the burning corpse) is NOT reproduced, nor EFFECT_1's
//    PERIODIC_TRIGGER_SPELL of 50350 (a DUMMY aura: the flames' visual), nor the channel's client visual.
struct LocalVehicleChannel { uint32_t spell, entry, durationMs, tickMs, damageLow, damageHigh; uint8_t school; float radius, coneHalf; };
static constexpr LocalVehicleChannel kLocalVehicleChannels[] = {
    {50348u, 28005u, 8000u, 1000u, 4376u, 5626u, 4u, 40.f, 30.f*3.14159265f/180.f},
};
static const LocalVehicleChannel* localVehicleChannel(uint32_t spell) {
    for(const auto& c:kLocalVehicleChannels)if(c.spell==spell)return &c;
    return nullptr;
}
struct LocalVehicleChannelRun { uint64_t hull=0, driver=0; uint32_t spell=0, remainingMs=0, nextMs=0; float x=0, y=0, z=0, o=0;
                                std::vector<std::pair<uint64_t,uint32_t>> targets; };
std::vector<LocalVehicleChannelRun> vehicleChannels;
bool vehicleChanneling(uint64_t hull) const {
    return std::any_of(vehicleChannels.begin(),vehicleChannels.end(),[&](const auto& c){return c.hull==hull;});
}
void tickVehicleChannels(uint32_t elapsedMs, const std::vector<LocalRealmPlayer*>& players) {
    for(size_t i=0;i<vehicleChannels.size();++i) {
        const auto* row=localVehicleChannel(vehicleChannels[i].spell);
        uint32_t rest=std::min(elapsedMs,vehicleChannels[i].remainingMs);
        while(rest) {
            auto& c=vehicleChannels[i];
            auto* hull=npc(c.hull);auto* driver=player(c.driver,players);
            if(!hull||hull->dead||!hull->health||localNpcStunned(*hull)||!driver||driver->vehicleGuid!=c.hull||
               distance2(hull->x,hull->y,hull->z,c.x,c.y,c.z)>.000001f||std::abs(std::remainder(hull->orientation-c.o,6.2831853f))>.0001f) {
                LOG_INFO("[LOCAL_VEHICLE] channel interrupted hull=",c.hull," spell=",c.spell);
                c.remainingMs=0;break;
            }
            const auto step=std::min(rest,c.nextMs);rest-=step;c.nextMs-=step;c.remainingMs-=step;
            if(c.nextMs)continue;
            c.nextMs=row->tickMs;
            const auto targets=c.targets;const uint64_t hullGuid=c.hull;
            for(const auto& [guid,amount]:targets) {
                auto* h=npc(hullGuid);auto* m=npc(guid);auto* d=player(vehicleChannels[i].driver,players);
                if(!h||h->dead||!m||m->dead||!d)continue;
                damageNpcByVehicle(*m,*h,*d,amount,row->spell,row->school,players);
            }
        }
    }
    std::erase_if(vehicleChannels,[](const LocalVehicleChannelRun& c){return !c.remainingMs;});
}
// P14 24 / 25: Gymer (29884, The Storm King's Vengeance; spell_quest.cpp's Quest_The_Storm_King):
//  - 24 Gymer's Grab 55516 (spell_q12919_gymers_grab): SCRIPT_EFFECT at TARGET_UNIT_NEARBY_ENTRY (30 yd) on one of the
//    implicit-target condition's entries (kLocalGymerGrabEntries, ten OR groups); the creature hit casts Ride Gymer 43671
//    with BasePoints 2 (CONTROL_VEHICLE seat 1, the passenger seat) at Gymer and Grabbed 55424 at itself (MOD_STUN, no
//    duration); a Storm Cloud 29939 also casts Healing Winds 55549 at Gymer (10 s: OBS_MOD_HEALTH 10 % and
//    PERIODIC_ENERGIZE 100 energy every 2 s).
//  - 25 Gymer's Throw 55421 (spell_q12919_gymers_throw): the passenger of seat 1 leaves the seat (ExitVehicle: on the
//    ground under Gymer) and Gymer casts Vargul Explosion 55569 at it - a PERIODIC_TRIGGER_SPELL of 55571 after 1 s, cast by
//    the thrown creature (SpellInfo::NeedsToBeTriggeredByCaster is false for 55569): 21876-28126 physical SCHOOL_DAMAGE at
//    TARGET_UNIT_SRC_AREA_ENTRY, the condition's entries (kLocalGymerBlastEntries) within 50 yd of it, itself among them.
// Deviations: a grab with seat 1 taken is refused (AzerothCore's Vehicle::AddPassenger would put the earlier passenger out);
// Grabbed lasts 10 minutes here (the creature's stun, MECHANIC_STUN immunity and diminishing as vehicleStunNpc's); the
// blast's damage and kills are the driver's (in AzerothCore the thrown creature deals them, the kill credit following the
// victims' loot recipient - Unit::Kill); the blast needs the driver still in the realm; the throw's arc is not shown.
static constexpr uint32_t kLocalGymerGrabEntries[]={29887u,29889u,29890u,29891u,29892u,29893u,29894u,29897u,29934u,29939u};
static constexpr uint32_t kLocalGymerBlastEntries[]={29887u,29889u,29890u,29891u,29892u,29893u,29894u,29897u,29934u,29935u};
static constexpr uint32_t kLocalGymerStormCloud=29939u, kLocalGymerGrabbed=55424u, kLocalGymerHealingWinds=55549u, kLocalGymerBlast=55571u;
struct LocalVehicleHullHot { uint64_t hull=0; uint32_t spell=0, remainingMs=0, nextMs=0, intervalMs=0, healPct=0, energy=0; };
std::vector<LocalVehicleHullHot> vehicleHullHots;
struct LocalVehicleBlast { uint64_t hull=0, driver=0, source=0; uint32_t delayMs=0; };
std::vector<LocalVehicleBlast> vehicleBlasts;
void tickVehicleGymer(uint32_t elapsedMs, const std::vector<LocalRealmPlayer*>& players) {
    // Healing Winds on the hull: AuraEffect::HandleObsModHealthAuraTick / HandlePeriodicEnergizeAuraTick every 2 s.
    for(auto& h:vehicleHullHots)for(uint32_t rest=std::min(elapsedMs,h.remainingMs);rest;) {
        const auto step=std::min(rest,h.nextMs);rest-=step;h.nextMs-=step;h.remainingMs-=step;
        if(h.nextMs)continue;
        h.nextMs=h.intervalMs;
        auto* hull=npc(h.hull);if(!hull||hull->dead||!hull->health){h.remainingMs=0;break;}
        LocalSpellDefinition healDef;healDef.id=h.spell;healDef.schoolMask=1;
        npcEntryHealCreature(hull->guid,*hull,healDef,uint32_t(uint64_t(hull->maxHealth)*h.healPct/100u),players);
        if((hull=npc(h.hull)))if(const auto* kit=content->vehicleKitFor(hull->vehicleId,localVehicleBarEntry(*hull));kit&&kit->powerType==LocalVehiclePowerType::Energy)
            hull->vehiclePower=std::min(kit->maxPower,hull->vehiclePower+h.energy);
    }
    std::erase_if(vehicleHullHots,[](const auto& h){return !h.remainingMs;});
    std::vector<LocalVehicleBlast> due;
    for(auto& b:vehicleBlasts){if(b.delayMs>elapsedMs){b.delayMs-=elapsedMs;continue;}b.delayMs=0;due.push_back(b);}
    std::erase_if(vehicleBlasts,[](const auto& b){return !b.delayMs;});
    for(const auto& b:due) {
        const auto* src=npc(b.source);auto* driver=player(b.driver,players);
        if(!src||src->dead||!driver||!npc(b.hull))continue; // the aura's target gone: no trigger
        const float cx=src->x,cy=src->y,cz=src->z;const uint32_t mapId=src->mapId,instanceId=src->instanceId;
        std::vector<uint64_t> hit;
        for(const auto& m:npcs) {
            if(m.dead||!m.health||m.npcDespawned||m.npcUnsummoned||m.mapId!=mapId||m.instanceId!=instanceId||m.vehicleId||m.transportEntry||
               !localPhaseVisible(driver->phaseMask,m.requiredPhaseMask,m.excludedPhaseMask)||
               std::find(std::begin(kLocalGymerBlastEntries),std::end(kLocalGymerBlastEntries),m.entry)==std::end(kLocalGymerBlastEntries))continue;
            const float r=50.f+localCreatureCombatReach(content->npc(m.entry));
            if(distance2(cx,cy,cz,m.x,m.y,m.z)<=r*r&&(m.guid==b.source||collision.isInLineOfSight(mapId,cx,cy,cz+2,m.x,m.y,m.z+2,false)))hit.push_back(m.guid);
        }
        std::sort(hit.begin(),hit.end());
        for(const auto guid:hit) {
            auto* h=npc(b.hull);auto* m=npc(guid);auto* d=player(b.driver,players);
            if(!h||!m||m->dead||!d)continue;
            damageNpcByVehicle(*m,*h,*d,21876u+meleeRoll(6250u),kLocalGymerBlast,kLocalVehiclePhysicalSchool,players);
        }
        LOG_INFO("[LOCAL_VEHICLE] vargul explosion source=",b.source," hits=",hit.size());
    }
}
// P14 26: the Tamed Jormungar's (30301, The Iron Colossus) Submerge 56504 and Emerge 56508 (spell_q13007_iron_colossus,
// zone_storm_peaks.cpp: the DUMMY's default effect prevented):
//  - Submerge: Submerged State Aura 56512 on the hull, ApplySpellImmune(IMMUNITY_ID) to the Iron Colossus's Ground Slam
//    61673, the bar emptied but for Emerge (m_spells[0]; the kit VEHICLE_ENTRY_KIT_BIT | kLocalJormungarSubmergedBar,
//    patch_vehicle_catalog.py SCRIPT_BARS) - VehicleSpellInitialize sends it to the driver.
//  - Emerge: the aura and the immunity go, the template's bar comes back.
// NOT reproduced: the root and UNIT_FLAG_DISABLE_MOVE the script lifts on Submerge and puts back on Emerge (the realm lets
// the driver move the hull either way), 56512's PERIODIC_TRIGGER_SPELL of 34039 (the burrow visual).
static constexpr uint32_t kLocalJormungarSubmerge=56504u, kLocalJormungarEmerge=56508u, kLocalJormungarSubmergedAura=56512u,
                          kLocalColossusGroundSlam=61673u, kLocalJormungarSubmergedBar=0x01000000u|30301u;
/// P14 a creature's script-granted immunity to one spell (Unit::ApplySpellImmune IMMUNITY_ID while it holds an aura).
bool npcScriptSpellImmune(const LocalRealmNpc& m,uint32_t spell) const {
    if(spell!=kLocalColossusGroundSlam)return false;
    return std::any_of(m.npcBuffs.begin(),m.npcBuffs.end(),[](const LocalNpcBuff& b){return b.spellId==kLocalJormungarSubmergedAura&&(b.indefinite||b.remainingMs);});
}
// P14 27 / 28: Prince Arthas Menethil 32326 (The Hunter and the Prince 13361 / 13400; creature_template_spell slots 0 and 3):
//  - 27 Parry 60617: on the hull for 2 s, MOD_PARRY_PERCENT 100 and a PROC_TRIGGER_SPELL of Energize 60628 (ENERGIZE_PCT 25 %
//    mana on the hull) with one charge - DBC ProcFlags 0x2A8 (a melee or ranged auto attack or a melee / ranged class spell
//    taken), spell_proc HitMask PROC_HIT_PARRY (2026_02_18_01). The first such hit from in front of the hull (Unit::
//    RollMeleeOutcomeAgainst: no parry from behind) is parried, the charge spent, the mana given (vehicleParry).
//  - 28 Annihilate 60642 (25 yd, 10000 mana, 15 s): JUMP to the aimed enemy, WEAPON_DAMAGE 400000 plus the hull's weapon
//    (physical, armor-reduced) and MOD_STUN 6 s on it.
// NOT reproduced: the parry roll (100 % plus the base is a certain parry from in front), the jump's arc (the hull is placed
// at melee reach of the target at once, vehicleLeapTo), Annihilate's hit roll.
static constexpr uint32_t kLocalArthasParry=60617u, kLocalArthasParryEnergize=60628u, kLocalArthasAnnihilate=60642u;
/// P14 Parry's charge (kLocalArthasParry on the victim): a parryable hit (an auto attack, or a melee / ranged class spell, not
/// periodic) from in front of it is parried - the aura goes and Energize gives the hull 25 % of its kit's mana. True: parried.
bool vehicleParry(LocalRealmNpc& victim,const LocalRealmNpc& attacker,uint32_t spellId) {
    const auto held=std::find_if(victim.npcBuffs.begin(),victim.npcBuffs.end(),[](const LocalNpcBuff& b){return b.spellId==kLocalArthasParry&&b.remainingMs;});
    if(held==victim.npcBuffs.end())return false;
    if(spellId){const auto* d=content->spell(spellId);if(!d||(d->sourceDamageClass!=2&&d->sourceDamageClass!=3))return false;}
    float angle=std::atan2(attacker.y-victim.y,attacker.x-victim.x)-victim.orientation;
    while(angle>3.14159265f)angle-=6.2831853f;while(angle<-3.14159265f)angle+=6.2831853f;
    if(std::fabs(angle)>3.14159265f/2.f)return false; // HasInArc(M_PI): behind it, no parry
    victim.npcBuffs.erase(held);
    if(const auto* kit=victim.vehicleId?content->vehicleKitFor(victim.vehicleId,localVehicleBarEntry(victim)):nullptr;kit&&kit->powerType==LocalVehiclePowerType::Mana)
        victim.vehiclePower=std::min(kit->maxPower,victim.vehiclePower+kit->maxPower/4u);
    LOG_INFO("[LOCAL_VEHICLE] parry hull=",victim.guid," attacker=",attacker.guid," spell=",spellId," energize=",kLocalArthasParryEnergize);
    return true;
}
// the Coldwind Trees (gameobject 188539, map 571) Gather Lumber 47939 asks for within 5 yd (its condition rows on
// GAMEOBJECT_SRC_AREA): {map, x, y, z}.
struct LocalColdwindTreeSpot { uint32_t mapId; float x,y,z; };
static constexpr LocalColdwindTreeSpot kLocalColdwindTreeSpots[]={{571u,4845.31f,722.253f,169.17f},{571u,4845.7f,676.941f,164.153f},{571u,4822.57f,667.138f,166.122f},{571u,4839.79f,809.953f,162.174f},{571u,4891.1f,799.213f,168.982f},{571u,4809.47f,874.157f,163.887f},{571u,4896.82f,854.509f,175.638f},{571u,4871.93f,718.883f,165.389f},{571u,4890.05f,970.961f,209.215f},{571u,4945.86f,839.205f,190.655f},{571u,4819.29f,791.739f,166.832f},{571u,4928.49f,726.893f,178.048f},{571u,4822.72f,801.239f,166.113f},{571u,4890.22f,789.971f,166.396f},{571u,4878.45f,770.786f,163.012f},{571u,4893.44f,709.847f,164.757f},{571u,4938.0f,853.88f,188.108f},{571u,4928.94f,976.366f,213.808f},{571u,4902.95f,997.422f,217.072f},{571u,4909.81f,998.52f,217.531f},{571u,4900.1f,1009.84f,221.087f},{571u,5122.28f,1034.12f,227.3f},{571u,5135.16f,1036.44f,225.743f},{571u,5122.98f,1091.06f,226.133f},{571u,5113.76f,1088.34f,227.637f},{571u,5107.94f,1096.34f,225.509f},{571u,5152.66f,1080.67f,223.805f},{571u,5189.05f,1086.04f,220.835f},{571u,5179.04f,1072.71f,221.845f},{571u,5222.16f,1092.08f,219.521f},{571u,5251.86f,1079.0f,220.952f},{571u,4842.25f,665.081f,163.005f},{571u,4850.29f,659.384f,162.029f}};
/// The scripted ability `script` of `hull` driven by `p`: 0 used, 1 no target in range.
// P14 33-38, the bar spells patch_vehicle_catalog.py refused for their shape until P14 (AzerothCore 4e80596):
//  33 the Njorndar Proto-Drake's (30564) Burst of Speed 57493: APPLY_AURA MOD_FLIGHT_SPEED_NOT_STACKING (210) 100 % at
//     TARGET_UNIT_CASTER (the hull), 8 s - npcHullFlightSpeedFactor multiplies it in.
//  34 Kartak the Abominable's (28116) Boulder Throw 52272: Targets TARGET_FLAG_DEST_LOCATION (the client's ground point, 40 yd),
//     SCHOOL_DAMAGE 11400-12600 physical and KNOCK_BACK at TARGET_UNIT_DEST_AREA_ENEMY (8 yd), both limited by the implicit-target
//     conditions to the Sparktouched Warrior 28111 / Oracle 28112. NOT reproduced: the knockback and the 20 yd/s boulder's flight.
//  35 Kartak's Consume Gorloc 52274: its cast conditions (CONDITION_SOURCE_TYPE_SPELL: CONDITION_NEAR_CREATURE 28111 / 28112
//     within 7 yd, dead) ask for a Sparktouched corpse; OBS_MOD_HEALTH 5 % of the hull's maximum health every 2 s for 10 s at
//     the caster; the SCRIPT_EFFECT at TARGET_SRC_CASTER + TARGET_UNIT_SRC_AREA_ENTRY (7 yd) is unscripted, and SpellInfo::
//     CheckTarget refuses dead targets (no SPELL_ATTR2_ALLOW_DEAD_TARGET), so only living Sparktouched within 7 yd (the
//     player-controlled caster's leeway: their combat reach) are hit - their SmartAI SPELLHIT despawns them.
//  36 the Lithe Stalker's (30895) Iron Chain 58203: at the aimed Scourge Bomb 31075 not yet chained (CONDITION_SOURCE_TYPE_SPELL:
//     the entry, no 58203 on it; 20 yd) the DUMMY aura for good, at the caster MOD_DECREASE_SPEED 70 % and MOD_PACIFY for good;
//     the bomb's SmartAI SPELLHIT follows the caster (the hull) and starts its Scourge Bomb Aura. NOT reproduced: the hull's
//     MOD_PACIFY (Heave and Throw Rock stay usable).
//  37 Snorri's (30124) Gather Snow 56750: Spell::CheckCast's RequiresSpellFocus 1575 - a Snowdrift 192075 within its 20 yd radius
//     (kLocalSnowdrifts: the ten spawns, phase 4) - then its DUMMY aura on the hull for 20 s; Throw Snowball 56753 has it as
//     CasterAuraSpell and spell_linked_spell 56753 -> -56750 takes it at the throw (useVehicleAbility, kLocalVehicleCasterAuras).
//  38 the Flamebringer's (27292) Molten Fury 52812 (1.5 s cast): SCHOOL_DAMAGE 1143-1397 fire and PERIODIC_DAMAGE 833-967 every
//     1 s for 5 s at TARGET_UNIT_NEARBY_ENTRY (60 yd) - the conditions' Thane Torvald Eriksson 27377. NOT reproduced: the 18 yd/s
//     missile's flight; a killing tick of the aura is the hull's kill (the holder ticks), the thane's loot already the driver's.
// Rocket Jump 44608 (the Iron Rune Construct 24825's second step) stays refused: the Transport Bots hear it and DO_ACTION the
// construct, whose own SmartAI (ACTION_DONE -> Rocket Jump 44626 and the flight paths 24826-24832) the generated tables do not
// install.
static constexpr float kLocalSnowdrifts[][3]={{7218.64f,-3529.71f,828.539f},{7201.17f,-3556.13f,828.03f},{7230.44f,-3555.63f,841.772f},
    {7169.6f,-3615.71f,830.249f},{7121.83f,-3542.56f,835.008f},{7131.5f,-3584.22f,840.195f},{7162.55f,-3582.66f,830.36f},
    {7176.21f,-3511.2f,833.381f},{7148.73f,-3559.17f,830.36f},{7165.47f,-3639.53f,832.157f}};
int vehicleScriptedAbility(LocalRealmPlayer& p, LocalRealmNpc& hull, uint32_t script, uint64_t aimedGuid, const std::vector<LocalRealmPlayer*>& players,
                           uint32_t spell = 0, const float* dest = nullptr) {
    const auto usable=[&](const LocalRealmNpc& m){
        return !m.dead&&m.health&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==hull.mapId&&m.instanceId==hull.instanceId&&
               localPhaseVisible(p.phaseMask,m.requiredPhaseMask,m.excludedPhaseMask);};
    if(script==4) { // Ram: the cone's damage, then the buildings in front
        const auto* ram=localVehicleRam(spell);
        if(!ram)return 1;
        const uint64_t hullGuid=hull.guid;
        const float half=104.f*3.14159265f/360.f;
        std::vector<uint64_t> hit;
        for(const auto& m:npcs)if(vehicleScriptEnemy(hull,&p,m)&&!m.vehicleId&&!m.transportEntry) {
            const float r=ram->coneRadius+localCreatureCombatReach(content->npc(m.entry));
            if(distance2(hull.x,hull.y,hull.z,m.x,m.y,m.z)>r*r)continue;
            float angle=std::atan2(m.y-hull.y,m.x-hull.x)-hull.orientation;
            while(angle>3.14159265f)angle-=6.2831853f;while(angle<-3.14159265f)angle+=6.2831853f;
            if(std::fabs(angle)<=half&&collision.isInLineOfSight(hull.mapId,hull.x,hull.y,hull.z+2,m.x,m.y,m.z+2,false))hit.push_back(m.guid);
        }
        std::sort(hit.begin(),hit.end()); // the same order on every peer
        for(const auto guid:hit) {
            auto* h=npc(hullGuid);auto* m=npc(guid);if(!h||h->dead||!m||m->dead)continue;
            const uint32_t amount=ram->damageLow+(ram->damageHigh>ram->damageLow?meleeRoll(ram->damageHigh-ram->damageLow):0u);
            damageNpcByVehicle(*m,*h,p,amount,ram->spell,kLocalVehiclePhysicalSchool,players);
            if(auto* heard=npc(guid);heard&&!heard->dead)smartFireEvents(*heard,kLocalSmartEventSpellHit,p.guid,players,ram->spell,kLocalVehiclePhysicalSchool);
        }
        const auto* h=npc(hullGuid);
        if(!h)return 0;
        const float reach=localCreatureCombatReach(content->npc(h->entry));
        const float dist=ram->buildingCone?ram->buildingRadius*.5f:std::max(ram->buildingRadius,reach);
        const float bx=h->x+dist*std::cos(h->orientation),by=h->y+dist*std::sin(h->orientation),bz=h->z;
        if(localSaBuildingDamage(ram->spell))(void)damageStrandGates(p,ram->spell,bx,by,bz);
        if(localIcBuildingDamage(ram->spell))(void)damageConquestGates(p,ram->spell,bx,by,bz,players);
        if(localWgBuildingDamage(ram->spell))(void)damageWintergraspBuildings(p,ram->spell,bx,by,bz,players);
        LOG_INFO("[LOCAL_VEHICLE] ram hull=",hullGuid," spell=",ram->spell," hits=",hit.size());
        return 0;
    }
    if(script==10) { // 4.1663 an area strike (kLocalVehicleAreaStrikes)
        const auto* row=localVehicleAreaStrike(spell);
        if(!row)return 1;
        const uint64_t hullGuid=hull.guid;
        const auto leap=[&]{
            if(row->leap<=0.f)return;
            if(auto* h=npc(hullGuid))vehicleLeapTo(*h,h->x+row->leap*std::cos(h->orientation),h->y+row->leap*std::sin(h->orientation),players);
        };
        if(!row->leapAfter)leap();
        const auto* h=npc(hullGuid);
        if(!h)return 0;
        const float facing=h->orientation,cx=h->x+row->front*std::cos(facing),cy=h->y+row->front*std::sin(facing),cz=h->z; // 4.1720 front
        std::vector<uint64_t> hit,stunned;
        const auto named=[&](uint32_t entry){return std::find(row->entries.begin(),row->entries.end(),entry)!=row->entries.end();};
        for(const auto& m:npcs) {
            // P14 the unconditioned stun: every enemy in the radius
            if(row->stunMs&&!row->stunHit&&!m.vehicleId&&!m.transportEntry&&vehicleScriptEnemy(*h,&p,m)) {
                const float r=row->radius+localCreatureCombatReach(content->npc(m.entry));
                if(distance2(cx,cy,cz,m.x,m.y,m.z)<=r*r&&collision.isInLineOfSight(h->mapId,cx,cy,cz+2,m.x,m.y,m.z+2,false))stunned.push_back(m.guid);
            }
            if(row->entries[0]?!m.entry||!named(m.entry)||&m==h||!usable(m):!vehicleScriptEnemy(*h,&p,m))continue;
            if(m.vehicleId||m.transportEntry)continue;
            const float r=row->radius+localCreatureCombatReach(content->npc(m.entry));
            if(distance2(cx,cy,cz,m.x,m.y,m.z)>r*r)continue;
            if(row->coneHalf>0.f) {
                float angle=std::atan2(m.y-cy,m.x-cx)-facing;
                while(angle>3.14159265f)angle-=6.2831853f;while(angle<-3.14159265f)angle+=6.2831853f;
                if(std::fabs(angle)>row->coneHalf)continue;
            }
            if(collision.isInLineOfSight(h->mapId,cx,cy,cz+2,m.x,m.y,m.z+2,false))hit.push_back(m.guid);
        }
        std::sort(hit.begin(),hit.end()); // the same order on every peer
        for(const auto guid:hit) {
            auto* hh=npc(hullGuid);auto* m=npc(guid);if(!hh||hh->dead||!m||m->dead)continue;
            if(row->aura&&!npcAuraCount(*m,row->aura)&&m->npcBuffs.size()<kLocalMaxNpcBuffs) { // the marker lands with the hit
                LocalNpcBuff b;b.spellId=row->aura;b.casterGuid=hullGuid;b.indefinite=true;m->npcBuffs.push_back(b);
            }
            if(!row->heardOnly) {
                const auto* def=row->weaponPct?content->npc(hh->entry):nullptr;
                const uint32_t amount=row->weaponPct?(def?uint32_t(uint64_t(npcWeaponRoll(*hh,*def))*row->weaponPct/100u):0u):
                    row->damageBase+1u+(row->dieSides>1?meleeRoll(row->dieSides-1):0u);
                if(amount)damageNpcByVehicle(*m,*hh,p,amount,row->impact,row->school,players);
            }
            if(auto* heard=npc(guid);heard&&!heard->dead) {
                smartFireEvents(*heard,kLocalSmartEventSpellHit,p.guid,players,row->impact,row->school);
                if(row->stunHit)if(auto* hs=npc(hullGuid))if(auto* again=npc(guid);again&&!again->dead)vehicleStunNpc(*again,*hs,row->impact,row->stunMs);
            }
        }
        std::sort(stunned.begin(),stunned.end());
        for(const auto guid:stunned)if(auto* hh=npc(hullGuid))if(auto* m=npc(guid);m&&!m->dead)vehicleStunNpc(*m,*hh,row->impact,row->stunMs); // P14
        if(row->building) {
            const float bx=cx+25.f*std::cos(facing),by=cy+25.f*std::sin(facing);
            if(localIcBuildingDamage(row->building))(void)damageConquestGates(p,row->building,bx,by,cz,players);
        }
        if(row->leapAfter)leap();
        LOG_INFO("[LOCAL_VEHICLE] area strike hull=",hullGuid," spell=",spell," hits=",hit.size());
        return 0;
    }
    if(script==11) { // 4.1663 a charge at the aimed unit (kLocalVehicleCharges)
        const auto* row=localVehicleCharge(spell);
        auto* aimed=aimedGuid?npc(aimedGuid):nullptr;
        if(!row||!aimed||!vehicleScriptEnemy(hull,&p,*aimed))return 1;
        const float reach=localCreatureCombatReach(content->npc(aimed->entry));
        const float d2=distance2(hull.x,hull.y,hull.z,aimed->x,aimed->y,aimed->z);
        if(d2>(row->maxRange+reach)*(row->maxRange+reach)||d2<row->minRange*row->minRange)return 1;
        if(!collision.isInLineOfSight(hull.mapId,hull.x,hull.y,hull.z+2,aimed->x,aimed->y,aimed->z+2,false))return 1;
        const uint64_t hullGuid=hull.guid,aimedId=aimed->guid;
        const float dist=std::sqrt(d2),stop=std::max(0.f,dist-reach-localCreatureCombatReach(content->npc(hull.entry)));
        vehicleLeapTo(hull,hull.x+(aimed->x-hull.x)/std::max(dist,.01f)*stop,hull.y+(aimed->y-hull.y)/std::max(dist,.01f)*stop,players);
        if(auto* h=npc(hullGuid);h&&row->damageBase)if(auto* m=npc(aimedId);m&&!m->dead)
            damageNpcByVehicle(*m,*h,p,row->damageBase+1u+(row->dieSides>1?meleeRoll(row->dieSides-1):0u),spell,kLocalVehiclePhysicalSchool,players);
        if(auto* h=npc(hullGuid))if(auto* m=npc(aimedId);m&&!m->dead) {
            vehicleStunNpc(*m,*h,spell,row->stunMs);
            smartFireEvents(*m,kLocalSmartEventSpellHit,p.guid,players,spell,kLocalVehiclePhysicalSchool);
        }
        LOG_INFO("[LOCAL_VEHICLE] charge hull=",hullGuid," spell=",spell," target=",aimedId);
        return 0;
    }
    if(script==5) { // Rocket Jump: the hull's own SPELLHIT, at the focus it placed
        // Spell::CheckCast's RequiresSpellFocus 1479 (radius 4): the Iron Rune Transport Spell Focus (186952) the construct's
        // Just Summoned row placed at its summon spot for 60 s (the generator carries that row inert: the realm does not place
        // display-less objects) - the hull within 4 yd of its summon spot, within 60 s of a timed summon.
        constexpr float kFocusRadius=4.f;constexpr uint32_t kFocusMs=60000u;
        if(distance2(hull.x,hull.y,hull.z,hull.spawnX,hull.spawnY,hull.spawnZ)>kFocusRadius*kFocusRadius)return 1;
        if(hull.npcSummonLifetimeMs&&hull.npcSummonLifetimeMs-std::min(hull.npcSummonTimerMs,hull.npcSummonLifetimeMs)>kFocusMs)return 1;
        // EFFECT_0's DUMMY aura and EFFECT_1's ACTIVATE_OBJECT of Walt's Iron Rune Carving (186956, the carving's animation)
        // at the caster: the hull's SmartAI SPELLHIT hears the cast (the caster is the hull itself) and starts its jump path.
        const uint64_t hullGuid=hull.guid;
        smartFireEvents(hull,kLocalSmartEventSpellHit,hullGuid,players,spell,1);
        if(auto* again=npc(hullGuid))creatureAISpellHit(*again,hullGuid,spell,players);
        LOG_INFO("[LOCAL_VEHICLE] rocket jump hull=",hullGuid," player=",p.guid);
        return 0;
    }
    if(script==7) { // 4.1591 the Wild Wyrm's bar: the hull's own SpellHit (PortWildWyrm runs the SpellScripts)
        // The vehicle spells are cast by the hull (Grab On / Thrust Spear / Mighty Spear Thrust / Pry Jaws Open / Fatal Strike
        // at TARGET_UNIT_CASTER; Dodge Claws' aura at TARGET_UNIT_MASTER, the rider): the port reads the spell by id.
        const uint64_t hullGuid=hull.guid;
        creatureAISpellHit(hull,p.guid,spell,players);
        LOG_INFO("[LOCAL_VEHICLE] wild wyrm hull=",hullGuid," spell=",spell," player=",p.guid);
        return 0;
    }
    if(script==12) { // 4.1669 (12: 10-11 are 4.1663's) the tournament mounts' Duel (62863, spell_gen_tournament_duel)
        // The mount's SCRIPT_EFFECT at TARGET_UNIT_TARGET_ANY (10 yd): an aimed character with Player On Tournament Mount
        // (63034) and a vehicle base - or an aimed hull whose charmer is such a character - makes the rider cast Mounted
        // Duel (62875: SPELL_EFFECT_DUEL, DuelInfo::IsMounted) at them. The realm's duel request (LocalRealm, the social
        // state) takes it from mountedDuelRequests: the arbiter, the countdown and the answer are the ordinary duel's.
        const LocalRealmPlayer* target=nullptr;
        for(const auto* other:players)if(other&&other->guid==aimedGuid)target=other;
        if(!target)if(const auto* aimed=aimedGuid?npc(aimedGuid):nullptr)
            for(const auto* other:players)if(other&&other->vehicleGuid==aimed->guid&&other->vehicleControl)target=other;
        if(!target||target->guid==p.guid||target->dead||target->ghost||!target->vehicleGuid||!tournamentPlayerAura(*target,63034u)||
           target->mapId!=hull.mapId||target->instanceId!=hull.instanceId)return 1;
        if(distance2(hull.x,hull.y,hull.z,target->x,target->y,target->z)>10.f*10.f)return 1;
        if(mountedDuelRequests.size()<64)mountedDuelRequests.push_back({p.guid,target->guid});
        LOG_INFO("[LOCAL_VEHICLE] tournament duel player=",p.guid," target=",target->guid);
        return 0;
    }
    if(script==8)return pilgrimsBountyChairCast(p,hull,spell,aimedGuid); // 4.1598 the Pilgrim's Bounty chairs
    if(script==14) { // 4.1762 Xink's Shredder's Gather Lumber 47939: a Coldwind Tree within 5 yd of the shredder, then
        // CREATE_ITEM Coldwind Lumber 36733 (BasePoints 2, DieSides 3: 3 to 5) at the master. The tree's ACTIVATE_OBJECT
        // animation is not kept.
        bool near=false;
        for(const auto& t:kLocalColdwindTreeSpots)if(t.mapId==hull.mapId&&!hull.instanceId&&distance2(hull.x,hull.y,hull.z,t.x,t.y,t.z)<=5.f*5.f)near=true;
        if(!near||!content||!content->item(36733u))return 1;
        const uint32_t count=3u+meleeRoll(2u);
        const bool stored=addItem(p,*content,36733u,count);
        if(stored)questStatus(p,*content);
        LOG_INFO("[LOCAL_VEHICLE] gather lumber player=",p.guid," count=",count," stored=",stored?1:0);
        return 0;
    }
    if(script==21) { // 4.1900 the Mutated Abomination's bar (PortMutatedAbomination::useAbility: spell_putricide_eat_ooze ...)
        auto* abomination=dynamic_cast<PortMutatedAbomination*>(ensureCreatureAI(hull,players));
        if(!abomination)return 1;
        const uint64_t hullGuid=hull.guid;
        const int code=abomination->useAbility(p,spell,aimedGuid);
        LOG_INFO("[LOCAL_VEHICLE] mutated abomination hull=",hullGuid," spell=",spell," target=",aimedGuid," code=",code);
        return code;
    }
    if(script==13) { // 4.1716 the Oculus drakes' bar (PortOculusDrake::useAbility runs the drakes' SpellScripts / AuraScripts)
        auto* drake=dynamic_cast<PortOculusDrake*>(ensureCreatureAI(hull,players));
        if(!drake)return 1;
        const uint64_t hullGuid=hull.guid;
        const int code=drake->useAbility(p,spell,aimedGuid);
        LOG_INFO("[LOCAL_VEHICLE] oculus drake hull=",hullGuid," spell=",spell," target=",aimedGuid," code=",code);
        return code;
    }
    if(script==9) { // 4.1614 a summon in front of the hull or at the aimed unit (kLocalVehicleSummons)
        const auto* row=localVehicleSummon(spell);
        if(!row)return 1;
        float x=hull.x+row->distance*std::cos(hull.orientation),y=hull.y+row->distance*std::sin(hull.orientation),z=hull.z;
        if(row->atTarget) {
            auto* aimed=aimedGuid?npc(aimedGuid):nullptr;
            if(!aimed||aimed->guid==hull.guid||!usable(*aimed)||distance2(hull.x,hull.y,hull.z,aimed->x,aimed->y,aimed->z)>row->range*row->range)return 1;
            x=aimed->x;y=aimed->y;z=aimed->z;
        }
        auto* summoned=npcSummonAt(hull.mapId,hull.instanceId,hull.guid,row->entry,x,y,z,hull.orientation,kLocalSummonTimed,row->durationMs,row->summonSpell,players);
        if(!summoned)return 1;
        ensureCreatureAI(*summoned,players);
        if(row->boardsRider&&summoned->vehicleId&&summoned->vehicleSeatCount&&pendingVehicleBoards.size()<64)
            pendingVehicleBoards.push_back({p.guid,summoned->guid}); // 4.1655 the ride at the summon, from the hull's seat
        LOG_INFO("[LOCAL_VEHICLE] summon hull=",hull.guid," spell=",spell," entry=",row->entry);
        return 0;
    }
    if(script==6) { // Ice Lance: a DUMMY at the aimed unit, heard by its script
        // 55046 (TARGET_UNIT_TARGET_ANY, 37 yd): the hull casts at the driver's target; npc_brunnhildar_prisoner's SpellHit
        // (PortBrunnhildarPrisoner) reads the caster's free seats. Only a creature target is kept (a character hears nothing).
        auto* aimed=aimedGuid?npc(aimedGuid):nullptr;
        if(!aimed||aimed->guid==hull.guid||!usable(*aimed)||distance2(hull.x,hull.y,hull.z,aimed->x,aimed->y,aimed->z)>37.f*37.f)return 1;
        const uint64_t hullGuid=hull.guid,aimedId=aimed->guid;
        smartFireEvents(*aimed,kLocalSmartEventSpellHit,hullGuid,players,spell,16);
        if(auto* again=npc(aimedId))creatureAISpellHit(*again,hullGuid,spell,players);
        LOG_INFO("[LOCAL_VEHICLE] ice lance hull=",hullGuid," target=",aimedId);
        return 0;
    }
    if(script==16) { // P14 Load into Catapult 64414 (the Demolisher Mechanic Seat's bar): CONTROL_VEHICLE of the Salvaged Demolisher
        // (its condition: entry 33109 - the hull carrying this seat) in its seat 3 (BasePoints 3 + 1 - 1), spell_load_into_catapult_
        // aura's Passenger Loaded 62340 on the Demolisher while the character rides there.
        constexpr uint32_t kDemolisher=33109u;constexpr uint8_t kCatapultSeat=3;
        uint64_t parentGuid=0;for(const auto& r:vehicleRiders)if(r.rider==hull.guid){parentGuid=r.vehicle;break;}
        const auto* parent=parentGuid?npc(parentGuid):nullptr;
        if(!parent||parent->dead||!parent->health||parent->entry!=kDemolisher||parent->vehicleSeatCount<=kCatapultSeat)return 1;
        for(const auto* o:players)if(o&&o->vehicleGuid==parent->guid&&o->vehicleSeat==kCatapultSeat)return 1;
        if(const auto held=vehicleCreatureInSeat(parent->guid,kCatapultSeat);held&&npc(held)&&!npc(held)->dead)return 1;
        if(pendingVehicleSeatBoards.size()>=64)return 1;
        pendingVehicleSeatBoards.push_back({p.guid,parent->guid,kCatapultSeat,kLocalPassengerLoadedSpell});
        return 0;
    }
    if(script==17) { // P14 Throw Passenger 62324 (spell_vehicle_throw_passenger): with Passenger Loaded, the character in seat 3 leaves
        // the Demolisher and lands at the thrown point. The client's trajectory (TARGET_DEST_TRAJ) is the driver's aim here: the
        // seat's yaw and pitch at the Demolisher's 40 yd/s catapult speed, v^2 sin(2 pitch) / g on level ground, at most 60 yd.
        // NOT kept: the Hookshot onto a Flame Leviathan Seat (the realm installs no Leviathan seats).
        constexpr uint8_t kCatapultSeat=3;constexpr float kSpeed=40.f,kGravity=19.29110527f;
        if(!npcAuraCount(hull,kLocalPassengerLoadedSpell)||p.vehicleSeat>=hull.vehicleSeatCount)return 1;
        const LocalRealmPlayer* passenger=nullptr;
        for(const auto* o:players)if(o&&o->vehicleGuid==hull.guid&&o->vehicleSeat==kCatapultSeat&&!o->dead)passenger=o;
        if(!passenger||pendingVehicleThrows.size()>=64)return 1;
        const float yaw=hull.orientation+hull.vehicleAim[p.vehicleSeat][0];
        const float pitch=std::clamp(hull.vehicleAim[p.vehicleSeat][1],0.f,1.5707963f);
        const float reach=std::min(60.f,kSpeed*kSpeed*std::sin(2.f*pitch)/kGravity);
        const float x=passenger->x+reach*std::cos(yaw),y=passenger->y+reach*std::sin(yaw);
        pendingVehicleThrows.push_back({passenger->guid,hull.guid,x,y,groundZ(hull.mapId,x,y,passenger->z)});
        return 0;
    }
    if(script==18||script==19) { // P14 the Demolisher Mechanic Seat's pyrite: the Salvaged Demolisher carrying this seat
        constexpr uint32_t kDemolisher=33109u,kSafetyContainer=33218u;
        uint64_t parentGuid=0;for(const auto& r:vehicleRiders)if(r.rider==hull.guid){parentGuid=r.vehicle;break;}
        auto* parent=parentGuid?npc(parentGuid):nullptr;
        if(!parent||parent->dead||!parent->health||parent->entry!=kDemolisher)return 1;
        const auto kitPower=[&](const LocalRealmNpc& h){const auto* kit=content->vehicleKitFor(h.vehicleId,localVehicleBarEntry(h));return kit?kit->maxPower:100u;};
        if(script==18) { // Grab Crate 62479 at a Pyrite Safety Container (TARGET_UNIT_TARGET_ANY, 50 yd): spell_vehicle_grab_pyrite -
            // the seat casts Liquid Pyrite 62496 at the Demolisher (FORCE_CAST of Reload Ammo 62473 by the seat: ENERGIZE 25 of
            // the seat and of its vehicle), the container is taken (DespawnOrUnsummon 1300 ms). NOT kept: the seat's Liquid
            // Pyrite marker aura 62495 and the container riding the seat for that moment.
            auto* crate=aimedGuid?npc(aimedGuid):nullptr;
            if(!crate||crate->dead||crate->npcDespawned||crate->npcUnsummoned||crate->entry!=kSafetyContainer||crate->mapId!=hull.mapId||
               crate->instanceId!=hull.instanceId||distance2(hull.x,hull.y,hull.z,crate->x,crate->y,crate->z)>50.f*50.f)return 1;
            crate->npcDespawnPending=true;crate->npcDespawnDelayMs=1300;
            for(auto* h:{&hull,parent})h->vehiclePower=std::min(kitPower(*h),h->vehiclePower+25u);
            LOG_INFO("[LOCAL_VEHICLE] grab pyrite seat=",hull.guid," demolisher=",parent->guid," crate=",crate->guid);
            return 0;
        }
        // Increased Speed 62471: MOD_INCREASE_SPEED 100 % on the vehicle (TARGET_UNIT_VEHICLE) for 20 s and POWER_BURN 25 of its
        // energy (multiplier 0: no damage); the seat pays its own 25. NOT kept: the seat's own DUMMY aura.
        std::erase_if(parent->npcBuffs,[&](const LocalNpcBuff& b){return b.spellId==spell;});
        if(parent->npcBuffs.size()>=kLocalMaxNpcBuffs)return 1;
        LocalNpcBuff b;b.spellId=spell;b.casterGuid=hull.guid;b.remainingMs=b.durationMs=20000;b.speedPct=100;parent->npcBuffs.push_back(b);
        parent->vehiclePower-=std::min(parent->vehiclePower,25u);
        LOG_INFO("[LOCAL_VEHICLE] increased speed seat=",hull.guid," demolisher=",parent->guid);
        return 0;
    }
    if(script==20) { // P14 the Salvaged Chopper's First Aid Kit 64660: OBS_MOD_HEALTH (BasePoints 29 + 1: 30 % of the maximum health)
        // every second for 4 s on TARGET_UNIT_PASSENGER_1 - the character in its rear seat; none there: no target.
        const LocalRealmPlayer* rear=nullptr;
        for(const auto* o:players)if(o&&o->vehicleGuid==hull.guid&&o->vehicleSeat==1&&!o->dead&&o->health)rear=o;
        if(!rear||vehiclePassengerHeals.size()>=64)return 1;
        std::erase_if(vehiclePassengerHeals,[&](const auto& h){return h.target==rear->guid&&h.spell==spell;}); // a refresh
        vehiclePassengerHeals.push_back({hull.guid,rear->guid,spell,4000u,1000u,1000u,30u});
        return 0;
    }
    if(script==15) { // 4.1812 a heal on the hull and its driver (localVehicleHeal: Spell::EffectHeal at the caster and the master)
        const auto* heal=localVehicleHeal(spell);
        if(!heal||hull.dead||!hull.health)return 1;
        const uint32_t amount=heal->low+(heal->high>heal->low?meleeRoll(heal->high-heal->low):0u);
        LocalSpellDefinition healDef;healDef.id=heal->spell;healDef.schoolMask=1;
        npcEntryHealCreature(hull.guid,hull,healDef,amount,players);
        if(!p.dead&&p.health) {
            const uint32_t effective=std::min(healAbsorb(p,amount),p.maxHealth-p.health);
            p.health+=effective;
            LocalCombatEvent event{0,hull.guid,p.guid,heal->spell,p.mapId,p.instanceId,amount,effective,0,LocalCombatEventKind::DirectHeal};
            event.schoolMask=1;event.attackType=LocalCombatAttackType::Magic;event.positiveSpell=true;
            emitCombatEvent(event,players);
        }
        LOG_INFO("[LOCAL_VEHICLE] hull and driver heal hull=",hull.guid," player=",p.guid," amount=",amount);
        return 0;
    }
    if(script==22) { // P14 a devour (kLocalVehicleDevours): the nearest creature of the spell's entries rides the free seat
        const auto* row=localVehicleDevour(spell);
        if(!row||hull.dead||!hull.health||vehicleDevours.size()>=64)return 1;
        if(std::any_of(vehicleDevours.begin(),vehicleDevours.end(),[&](const auto& d){return d.hull==hull.guid;}))return 1;
        const int seat=vehicleFreePassengerSeat(hull,players);
        if(seat<0)return 1;
        uint64_t best=0;float bestD2=0.f;
        for(const auto& m:npcs) {
            if(&m==&hull||!usable(m)||(m.entry!=row->entryA&&(!row->entryB||m.entry!=row->entryB))||m.vehicleId||m.transportEntry||npcRidesVehicle(m.guid))continue;
            const float r=row->range+localCreatureCombatReach(content->npc(m.entry));
            const float d2=distance2(hull.x,hull.y,hull.z,m.x,m.y,m.z);
            if(d2>r*r||(best&&(d2>bestD2||(d2==bestD2&&m.guid>best))))continue;
            best=m.guid;bestD2=d2;
        }
        auto* rider=best?npc(best):nullptr;
        if(!rider)return 1;
        vehicleBoardCreature(hull,*rider,uint8_t(seat));
        if(!rider->lootOwner)rider->lootOwner=p.guid;
        vehicleDevours.push_back({hull.guid,rider->guid,p.guid,spell,row->durationMs,row->tickMs});
        LOG_INFO("[LOCAL_VEHICLE] devour hull=",hull.guid," rider=",rider->guid," spell=",spell," seat=",seat);
        return 0;
    }
    if(script==23) { // P14 a channeled cone (kLocalVehicleChannels): its targets when the cast bar ends
        const auto* row=localVehicleChannel(spell);
        if(!row||hull.dead||!hull.health||vehicleChanneling(hull.guid)||vehicleChannels.size()>=64)return 1;
        LocalVehicleChannelRun run;run.hull=hull.guid;run.driver=p.guid;run.spell=spell;run.remainingMs=row->durationMs;run.nextMs=row->tickMs;
        run.x=hull.x;run.y=hull.y;run.z=hull.z;run.o=hull.orientation;
        for(const auto& m:npcs) {
            if(&m==&hull||!usable(m)||m.entry!=row->entry||m.vehicleId||m.transportEntry)continue;
            const float r=row->radius+localCreatureCombatReach(content->npc(m.entry));
            if(distance2(hull.x,hull.y,hull.z,m.x,m.y,m.z)>r*r)continue;
            float angle=std::atan2(m.y-hull.y,m.x-hull.x)-hull.orientation;
            while(angle>3.14159265f)angle-=6.2831853f;while(angle<-3.14159265f)angle+=6.2831853f;
            if(std::fabs(angle)>row->coneHalf||!collision.isInLineOfSight(hull.mapId,hull.x,hull.y,hull.z+2,m.x,m.y,m.z+2,false))continue;
            run.targets.emplace_back(m.guid,row->damageLow+(row->damageHigh>row->damageLow?meleeRoll(row->damageHigh-row->damageLow):0u));
        }
        if(run.targets.empty())return 1;
        std::sort(run.targets.begin(),run.targets.end()); // the same order on every peer
        LOG_INFO("[LOCAL_VEHICLE] channel hull=",hull.guid," spell=",spell," targets=",run.targets.size());
        vehicleChannels.push_back(std::move(run));
        return 0;
    }
    if(script==24) { // P14 Gymer's Grab: the nearest grabbable creature within 30 yd rides seat 1, stunned
        const int seat=vehicleFreePassengerSeat(hull,players);
        if(seat!=1||hull.dead||!hull.health)return 1;
        uint64_t best=0;float bestD2=0.f;
        for(const auto& m:npcs) {
            if(&m==&hull||!usable(m)||m.vehicleId||m.transportEntry||npcRidesVehicle(m.guid)||
               std::find(std::begin(kLocalGymerGrabEntries),std::end(kLocalGymerGrabEntries),m.entry)==std::end(kLocalGymerGrabEntries))continue;
            const float r=30.f+localCreatureCombatReach(content->npc(m.entry));
            const float d2=distance2(hull.x,hull.y,hull.z,m.x,m.y,m.z);
            if(d2>r*r||(best&&(d2>bestD2||(d2==bestD2&&m.guid>best))))continue;
            best=m.guid;bestD2=d2;
        }
        auto* grabbed=best?npc(best):nullptr;
        if(!grabbed)return 1;
        vehicleBoardCreature(hull,*grabbed,1);
        vehicleStunNpc(*grabbed,hull,kLocalGymerGrabbed,600000u);
        if(grabbed->entry==kLocalGymerStormCloud&&vehicleHullHots.size()<64) {
            std::erase_if(vehicleHullHots,[&](const auto& h){return h.hull==hull.guid&&h.spell==kLocalGymerHealingWinds;}); // a refresh
            vehicleHullHots.push_back({hull.guid,kLocalGymerHealingWinds,10000u,2000u,2000u,10u,100u});
        }
        LOG_INFO("[LOCAL_VEHICLE] gymer grab hull=",hull.guid," npc=",grabbed->guid," entry=",grabbed->entry);
        return 0;
    }
    if(script==25) { // P14 Gymer's Throw: seat 1's passenger to the ground, the blast 1 s later around it
        const uint64_t passenger=vehicleCreatureInSeat(hull.guid,1);
        auto* thrown=passenger?npc(passenger):nullptr;
        if(!thrown||thrown->dead||vehicleBlasts.size()>=64)return 1;
        vehicleUnboardCreature(thrown->guid);
        thrown->x=hull.x;thrown->y=hull.y;thrown->z=groundZOr(hull.mapId,hull.x,hull.y,hull.z+5.f,hull.z);
        vehicleBlasts.push_back({hull.guid,p.guid,thrown->guid,1000u});
        LOG_INFO("[LOCAL_VEHICLE] gymer throw hull=",hull.guid," npc=",thrown->guid);
        return 0;
    }
    if(script==29) { // 4.1900 the Horde Siege Tank's Rescue Injured Soldier 47962 (The Plains of Nasam 11652)
        // spell_q11652_rescue_injured_soldier (2026_08_09_03): the aimed Injured Warsong soldier (conditions 17 / 47962: 27106,
        // 27107, 27108, 27110), not riding yet, climbs into the tank's first free passenger seat (Ride Vehicle 49242); seated, it
        // casts Soldier Rescued 47968 at the tank (its SmartAI's SPELLHIT_TARGET: its line, its buff) and
        // spell_q11652_soldier_rescued has the tank cast Soldier Rescued 47967 - KILL_CREDIT2 27109 for the driver. Every seat
        // taken: nobody picked up, no credit. The rider stays at its seat's offset (vehicleRiders) until the tank goes.
        auto* soldier=npc(aimedGuid);
        if(!soldier||!usable(*soldier)||(soldier->entry!=27106u&&soldier->entry!=27107u&&soldier->entry!=27108u&&soldier->entry!=27110u))return 1;
        if(distance2(hull.x,hull.y,hull.z,soldier->x,soldier->y,soldier->z)>30.f*30.f)return 1;
        if(std::any_of(vehicleRiders.begin(),vehicleRiders.end(),[&](const VehicleRider& r){return r.rider==soldier->guid;}))return 0;
        int seat=-1;
        for(uint8_t s=0;s<hull.vehicleSeatCount&&s<hull.vehicleSeatOffsets.size();++s) {
            if(s==hull.vehicleControllerSeat)continue;
            if(std::any_of(vehicleRiders.begin(),vehicleRiders.end(),[&](const VehicleRider& r){
                if(r.vehicle!=hull.guid||r.seat!=s)return false;const auto* m=npc(r.rider);return m&&!m->dead;}))continue;
            seat=s;break;
        }
        if(seat<0)return 0;
        const auto& off=hull.vehicleSeatOffsets[size_t(seat)];
        vehicleRiders.push_back({hull.guid,soldier->guid,uint8_t(seat),false,off[0],off[1],off[2]});
        const uint64_t soldierGuid=soldier->guid,hullGuid=hull.guid;
        if(auto* s=npc(soldierGuid))smartFireEvents(*s,kLocalSmartEventSpellHitTarget,hullGuid,players,47968u,0);
        npcKillCredit(p,27109u);
        LOG_INFO("[LOCAL_VEHICLE] soldier rescued hull=",hullGuid," soldier=",soldierGuid," seat=",seat);
        return 0;
    }
    if(script==26) { // P14 the jormungar's Submerge / Emerge
        if(hull.dead||!hull.health)return 1;
        std::erase_if(hull.npcBuffs,[](const LocalNpcBuff& b){return b.spellId==kLocalJormungarSubmergedAura;});
        if(spell==kLocalJormungarSubmerge) {
            if(hull.npcBuffs.size()>=kLocalMaxNpcBuffs)return 1;
            LocalNpcBuff b;b.spellId=kLocalJormungarSubmergedAura;b.casterGuid=hull.guid;b.indefinite=true;hull.npcBuffs.push_back(b);
            hull.vehicleBarEntry=kLocalJormungarSubmergedBar;
        } else hull.vehicleBarEntry=0;
        LOG_INFO("[LOCAL_VEHICLE] jormungar ",spell==kLocalJormungarSubmerge?"submerge":"emerge"," hull=",hull.guid);
        return 0;
    }
    if(script==27) { // P14 Arthas's Parry: the 2 s, one-charge parry on the hull (a recast refreshes it)
        if(hull.dead||!hull.health)return 1;
        std::erase_if(hull.npcBuffs,[](const LocalNpcBuff& b){return b.spellId==kLocalArthasParry;});
        if(hull.npcBuffs.size()>=kLocalMaxNpcBuffs)return 1;
        LocalNpcBuff b;b.spellId=kLocalArthasParry;b.casterGuid=hull.guid;b.remainingMs=b.durationMs=2000u;hull.npcBuffs.push_back(b);
        LOG_INFO("[LOCAL_VEHICLE] parry up hull=",hull.guid);
        return 0;
    }
    if(script==28) { // P14 Arthas's Annihilate: the jump to the aimed enemy, the blow and the stun
        auto* aimed=aimedGuid?npc(aimedGuid):nullptr;
        if(!aimed||!vehicleScriptEnemy(hull,&p,*aimed)||aimed->vehicleId||aimed->transportEntry)return 1;
        const float reach=localCreatureCombatReach(content->npc(aimed->entry));
        const float d2=distance2(hull.x,hull.y,hull.z,aimed->x,aimed->y,aimed->z);
        if(d2>(25.f+reach)*(25.f+reach)||!collision.isInLineOfSight(hull.mapId,hull.x,hull.y,hull.z+2,aimed->x,aimed->y,aimed->z+2,false))return 1;
        const uint64_t hullGuid=hull.guid,aimedId=aimed->guid;
        const float dist=std::sqrt(d2),stop=std::max(0.f,dist-reach-localCreatureCombatReach(content->npc(hull.entry)));
        vehicleLeapTo(hull,hull.x+(aimed->x-hull.x)/std::max(dist,.01f)*stop,hull.y+(aimed->y-hull.y)/std::max(dist,.01f)*stop,players);
        auto* h=npc(hullGuid);auto* m=npc(aimedId);const auto* def=h?content->npc(h->entry):nullptr;
        if(!h||!m||m->dead||!def)return 0;
        damageNpcByVehicle(*m,*h,p,400000u+npcWeaponRoll(*h,*def),kLocalArthasAnnihilate,kLocalVehiclePhysicalSchool,players);
        if(auto* hh=npc(hullGuid))if(auto* mm=npc(aimedId);mm&&!mm->dead)vehicleStunNpc(*mm,*hh,kLocalArthasAnnihilate,6000u);
        LOG_INFO("[LOCAL_VEHICLE] annihilate hull=",hullGuid," target=",aimedId);
        return 0;
    }
    if(script==33) { // P14 Burst of Speed 57493: the flight speed aura on the hull (a recast refreshes it)
        if(hull.dead||!hull.health)return 1;
        std::erase_if(hull.npcBuffs,[&](const LocalNpcBuff& b){return b.spellId==spell;});
        if(hull.npcBuffs.size()>=kLocalMaxNpcBuffs)return 1;
        LocalNpcBuff b;b.spellId=spell;b.casterGuid=hull.guid;b.remainingMs=b.durationMs=8000u;b.flightSpeedPct=100;b.flightSpeedStacks=true;
        hull.npcBuffs.push_back(b);
        LOG_INFO("[LOCAL_VEHICLE] burst of speed hull=",hull.guid);
        return 0;
    }
    if(script==34) { // P14 Kartak's Boulder Throw 52272 at the driver's ground point
        if(!dest||hull.dead||!hull.health)return 1;
        if(distance2(hull.x,hull.y,hull.z,dest[0],dest[1],dest[2])>40.f*40.f)return 1;
        std::vector<uint64_t> hit;
        for(const auto& m:npcs) {
            if((m.entry!=28111u&&m.entry!=28112u)||&m==&hull||!usable(m)||m.vehicleId||m.transportEntry||!vehicleScriptEnemy(hull,&p,m))continue;
            const float r=8.f+localCreatureCombatReach(content->npc(m.entry));
            if(distance2(dest[0],dest[1],dest[2],m.x,m.y,m.z)<=r*r&&collision.isInLineOfSight(hull.mapId,dest[0],dest[1],dest[2]+2,m.x,m.y,m.z+2,false))
                hit.push_back(m.guid);
        }
        std::sort(hit.begin(),hit.end()); // the same order on every peer
        const uint64_t hullGuid=hull.guid;
        for(const auto guid:hit) {
            auto* h=npc(hullGuid);auto* m=npc(guid);if(!h||h->dead||!m||m->dead)continue;
            damageNpcByVehicle(*m,*h,p,11400u+meleeRoll(1200u),spell,kLocalVehiclePhysicalSchool,players);
            if(auto* heard=npc(guid);heard&&!heard->dead)smartFireEvents(*heard,kLocalSmartEventSpellHit,p.guid,players,spell,kLocalVehiclePhysicalSchool);
        }
        LOG_INFO("[LOCAL_VEHICLE] boulder throw hull=",hullGuid," hits=",hit.size());
        return 0;
    }
    if(script==35) { // P14 Kartak's Consume Gorloc 52274: a Sparktouched corpse within 7 yd, the heal, the living ones hear it
        if(hull.dead||!hull.health||vehicleHullHots.size()>=64)return 1;
        const auto sparktouched=[](const LocalRealmNpc& m){return m.entry==28111u||m.entry==28112u;};
        bool corpse=false;
        for(const auto& m:npcs)if(sparktouched(m)&&m.dead&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==hull.mapId&&m.instanceId==hull.instanceId&&
            localPhaseVisible(p.phaseMask,m.requiredPhaseMask,m.excludedPhaseMask)&&distance2(hull.x,hull.y,hull.z,m.x,m.y,m.z)<=7.f*7.f){corpse=true;break;}
        if(!corpse)return 1;
        std::erase_if(vehicleHullHots,[&](const auto& h){return h.hull==hull.guid&&h.spell==spell;}); // a refresh
        vehicleHullHots.push_back({hull.guid,spell,10000u,2000u,2000u,5u,0u});
        std::vector<uint64_t> heard;
        for(const auto& m:npcs) {
            if(!sparktouched(m)||!usable(m)||m.vehicleId||m.transportEntry)continue;
            const float r=7.f+localCreatureCombatReach(content->npc(m.entry)),dx=m.x-hull.x,dy=m.y-hull.y; // TARGET_CHECK_ENTRY: 2D
            if(dx*dx+dy*dy<=r*r)heard.push_back(m.guid);
        }
        std::sort(heard.begin(),heard.end());
        for(const auto guid:heard)if(auto* m=npc(guid);m&&!m->dead)smartFireEvents(*m,kLocalSmartEventSpellHit,p.guid,players,spell,kLocalVehiclePhysicalSchool);
        LOG_INFO("[LOCAL_VEHICLE] consume gorloc hull=",hull.guid," heard=",heard.size());
        return 0;
    }
    if(script==36) { // P14 the Lithe Stalker's Iron Chain 58203 on a Scourge Bomb
        auto* bomb=aimedGuid?npc(aimedGuid):nullptr;
        if(!bomb||!usable(*bomb)||bomb->entry!=31075u||npcAuraCount(*bomb,spell)||hull.dead||!hull.health)return 1;
        const float r=20.f+localCreatureCombatReach(content->npc(bomb->entry));
        if(distance2(hull.x,hull.y,hull.z,bomb->x,bomb->y,bomb->z)>r*r||
           !collision.isInLineOfSight(hull.mapId,hull.x,hull.y,hull.z+2,bomb->x,bomb->y,bomb->z+2,false))return 1;
        if(bomb->npcBuffs.size()>=kLocalMaxNpcBuffs||hull.npcBuffs.size()>=kLocalMaxNpcBuffs)return 1;
        LocalNpcBuff chain;chain.spellId=spell;chain.casterGuid=hull.guid;chain.indefinite=true;bomb->npcBuffs.push_back(chain);
        std::erase_if(hull.npcBuffs,[&](const LocalNpcBuff& b){return b.spellId==spell;});
        LocalNpcBuff slow;slow.spellId=spell;slow.casterGuid=hull.guid;slow.indefinite=true;slow.speedPct=-70;hull.npcBuffs.push_back(slow);
        const uint64_t bombGuid=bomb->guid,hullGuid=hull.guid;
        smartFireEvents(*bomb,kLocalSmartEventSpellHit,hullGuid,players,spell,kLocalVehiclePhysicalSchool);
        if(auto* again=npc(bombGuid))creatureAISpellHit(*again,hullGuid,spell,players);
        LOG_INFO("[LOCAL_VEHICLE] iron chain hull=",hullGuid," bomb=",bombGuid);
        return 0;
    }
    if(script==37) { // P14 Snorri's Gather Snow 56750 at a Snowdrift
        if(hull.dead||!hull.health||hull.mapId!=571||hull.instanceId||!(p.phaseMask&4u))return 1;
        bool near=false;
        for(const auto& at:kLocalSnowdrifts)near=near||distance2(hull.x,hull.y,hull.z,at[0],at[1],at[2])<=20.f*20.f;
        if(!near)return 1;
        std::erase_if(hull.npcBuffs,[&](const LocalNpcBuff& b){return b.spellId==spell;});
        if(hull.npcBuffs.size()>=kLocalMaxNpcBuffs)return 1;
        LocalNpcBuff b;b.spellId=spell;b.casterGuid=hull.guid;b.remainingMs=b.durationMs=20000u;hull.npcBuffs.push_back(b);
        LOG_INFO("[LOCAL_VEHICLE] gather snow hull=",hull.guid);
        return 0;
    }
    if(script==38) { // P14 the Flamebringer's Molten Fury 52812 at Thane Torvald Eriksson, when the cast bar ends
        LocalRealmNpc* thane=nullptr;float best=60.f*60.f;
        for(auto& m:npcs)if(m.entry==27377u&&usable(m)){const float d2=distance2(hull.x,hull.y,hull.z,m.x,m.y,m.z);if(d2<=best){best=d2;thane=&m;}}
        if(!thane||hull.dead||!hull.health)return 1;
        const uint64_t thaneGuid=thane->guid,hullGuid=hull.guid;
        if(!thane->lootOwner)thane->lootOwner=p.guid;
        damageNpcByVehicle(*thane,hull,p,1143u+meleeRoll(254u),spell,4u,players);
        if(auto* m=npc(thaneGuid);m&&!m->dead) {
            std::erase_if(m->npcBuffs,[&](const LocalNpcBuff& b){return b.spellId==spell;});
            if(m->npcBuffs.size()<kLocalMaxNpcBuffs) {
                LocalNpcBuff dot;dot.spellId=spell;dot.casterGuid=hullGuid;dot.remainingMs=dot.durationMs=5000u;
                dot.holderDamage=833u+meleeRoll(134u);dot.holderIntervalMs=dot.holderNextMs=1000u;dot.holderSchool=4u;m->npcBuffs.push_back(dot);
            }
            smartFireEvents(*m,kLocalSmartEventSpellHit,p.guid,players,spell,4u);
            if(auto* again=npc(thaneGuid))creatureAISpellHit(*again,p.guid,spell,players);
        }
        LOG_INFO("[LOCAL_VEHICLE] molten fury hull=",hullGuid," thane=",thaneGuid);
        return 0;
    }
    if(script==2) { // Flurry of Claws: the aura (a recast refreshes it)
        std::erase_if(vehicleFlurries,[&](const LocalVehicleFlurry& f){return f.hull==hull.guid;});
        vehicleFlurries.push_back({hull.guid,p.guid,10000u,1000u});
        LOG_INFO("[LOCAL_VEHICLE] flurry of claws start hull=",hull.guid," player=",p.guid);
        return 0;
    }
    if(script==3) { // Crashing Wave: the 24 degree, 40 yd cone in front of the hull
        const float half=24.f*3.14159265f/360.f;
        std::vector<uint64_t> hit;
        for(const auto& m:npcs)if(vehicleScriptEnemy(hull,&p,m)) {
            const float r=40.f+localCreatureCombatReach(content->npc(m.entry));
            if(distance2(hull.x,hull.y,hull.z,m.x,m.y,m.z)>r*r)continue;
            float angle=std::atan2(m.y-hull.y,m.x-hull.x)-hull.orientation;
            while(angle>3.14159265f)angle-=6.2831853f;while(angle<-3.14159265f)angle+=6.2831853f;
            if(std::fabs(angle)<=half&&collision.isInLineOfSight(hull.mapId,hull.x,hull.y,hull.z+2,m.x,m.y,m.z+2,false))hit.push_back(m.guid);
        }
        std::sort(hit.begin(),hit.end());
        for(const auto guid:hit) {
            auto* m=npc(guid);if(!m||m->dead||hull.dead)continue;
            uint32_t amount=4164u+meleeRoll(674u);
            if(npcAuraCount(*m,kLocalWaterTerrorFrostNova))amount*=2u;
            if(!m->lootOwner)m->lootOwner=p.guid;
            damageNpcByNpc(*m,hull,amount,LocalMeleeOutcome::Hit,players,kLocalCrashingWave,8);
            if(auto* heard=npc(guid))smartFireEvents(*heard,kLocalSmartEventSpellHit,p.guid,players,kLocalCrashingWave,8);
        }
        LOG_INFO("[LOCAL_VEHICLE] crashing wave hull=",hull.guid," hits=",hit.size());
        return 0;
    }
    float range=0.f,radius=0.f;
    for(const auto& a:kLocalVehicleScriptedAreas)if(a.script==script){range=std::max(range,a.range);radius=std::max(radius,a.radius);}
    if(!range)return 1;
    const LocalRealmNpc* center=nullptr;
    if(auto* aimed=aimedGuid?npc(aimedGuid):nullptr;aimed&&usable(*aimed)&&vehicleScriptedAreaEntry(script,aimed->entry)&&
       distance2(hull.x,hull.y,hull.z,aimed->x,aimed->y,aimed->z)<=range*range)center=aimed;
    if(!center) {
        float best=range*range;
        for(const auto& m:npcs)if(usable(m)&&vehicleScriptedAreaEntry(script,m.entry)) {
            const float d2=distance2(hull.x,hull.y,hull.z,m.x,m.y,m.z);if(d2<=best){best=d2;center=&m;}
        }
    }
    if(!center)return 1;
    const float cx=center->x,cy=center->y,cz=center->z;
    std::vector<uint64_t> caught;
    for(const auto& m:npcs)if(usable(m)&&vehicleScriptedAreaEntry(script,m.entry)&&distance2(cx,cy,cz,m.x,m.y,m.z)<=radius*radius)caught.push_back(m.guid);
    for(const auto guid:caught)if(auto* m=npc(guid)) {
        const LocalVehicleScriptedArea* row=nullptr;
        for(const auto& a:kLocalVehicleScriptedAreas)if(a.script==script&&a.entry==m->entry){row=&a;break;}
        if(!row||npcAuraCount(*m,row->marker))continue; // "Already in fire"
        npcKillCredit(p,row->credit);
        npcEraseBuffs(*m,[&](const LocalNpcBuff& b){return b.spellId==row->marker;});
        if(m->npcBuffs.size()<kLocalMaxNpcBuffs) {
            LocalNpcBuff b;b.spellId=row->marker;b.casterGuid=m->guid;b.durationMs=b.remainingMs=row->markerMs;
            b.selfControl=5; // Ablaze: MOD_FEAR on itself (4.1276 a creature's own fear)
            m->npcBuffs.push_back(b);
        }
        LOG_INFO("[LOCAL_VEHICLE] scripted area hull=",hull.guid," script=",script," npc=",m->guid," credit=",row->credit," player=",p.guid);
    }
    return 0;
}
// ---------------------------------------------------------------- P16 the Icecrown gunship cannons
/// boss_icecrown_gunship_battle's cannons (Alliance Gunship Cannon 36838, Horde Gunship Cannon 36839; Vehicle 554 / 555).
/// Cannon Blast (69399 / 70172) and Incinerating Blast (70174 / 69401) are TARGET_DEST_TRAJ missiles: Spell::
/// SelectImplicitTrajTargets takes the driver's destination and the client's elevation, the flight lasts
/// CalculateDelayMomentForDst's dist2d / speedXY - here the speed the arc from the muzzle at the seat's aim pitch needs to
/// reach that point under Movement::gravity (the equation the client solves). At the impact the triggered spell (69400 /
/// 70173, 69402 / 70175): its SCHOOL_DAMAGE on the caster's enemies within 8 yd of the point (TARGET_DEST_DEST +
/// TARGET_UNIT_DEST_AREA_ENEMY) and the same on the enemy ship's creature within 200 yd (TARGET_UNIT_DEST_AREA_ENTRY, its
/// conditions: Orgrim's Hammer 37215 for the Alliance cannon's spells, The Skybreaker 37540 for the Horde's).
/// spell_igb_cannon_blast: OnCast the ENERGIZE (BasePoints 5 + 1d5 heat) and at 100 heat Overheat (69487) with the cannon's
/// SAY_OVERHEAT to its driver. spell_igb_incinerating_blast: 1000 + (heat - 10)^2 * 8 damage (the heat read at OnCast, before
/// its 10-heat cost), the heat 0 after the cast. Overheat (spell_igb_overheat_aura): 2.5 s without control of the cannon
/// (SMSG_CLIENT_CONTROL_UPDATE 0), every 250 ms 69488 for 10 heat (spell_igb_periodic_trigger_with_power_cost_aura: a cast
/// that pays its cost, or fails). Heat Drain 69470 (creature_template_addon): no regeneration, every 1 s 69471 for 1 heat.
/// DEVIATIONS: no missile visual; a destination farther than 200 yd is refused (the spell's range index is self).
struct IgbCannonShot { uint64_t owner=0,hull=0; uint32_t spell=0,remainingMs=0,damage=0,shipEntry=0,mapId=0,instanceId=0; uint8_t school=1; float x=0,y=0,z=0; };
std::vector<IgbCannonShot> igbCannonShots;
struct IgbCannonHeat { uint32_t drainMs=0,overheatMs=0,overheatTickMs=0; };
std::map<uint64_t,IgbCannonHeat> igbCannonHeat;
static constexpr float kIgbGravity=19.29110527038574f; // Movement::gravity
const char* igbCannonFire(LocalRealmPlayer& p,LocalRealmNpc& hull,uint32_t script,uint32_t spell,float dx,float dy,float dz,
                          const std::vector<LocalRealmPlayer*>& players) {
    if(!localIgbCannonHull(hull.entry))return "That ability does nothing here";
    auto& heat=igbCannonHeat[hull.guid];
    if(heat.overheatMs)return "The cannon is overheated";
    if(igbCannonsFrozen.count(hull.guid))return "The cannon is frozen"; // Below Zero's MOD_STUN (local_instance_ports.inc)
    if(!std::isfinite(dx)||!std::isfinite(dy)||!std::isfinite(dz)||distance2(hull.x,hull.y,hull.z,dx,dy,dz)>200.f*200.f)return "Out of range";
    if(igbCannonShots.size()>=64)return "Too many shots in flight";
    const auto* kit=content->vehicleKitFor(hull.vehicleId,localVehicleBarEntry(hull));
    const uint32_t maxHeat=kit?kit->maxPower:100u;
    // The flight: the arc from the muzzle at the seat's aim pitch through the destination.
    const auto origin=localVehicleSeatPosition(hull,p.vehicleSeat);
    const float ox=origin[0],oy=origin[1],oz=origin[2]+(kit?kit->muzzleHeight:1.5f);
    const float d=std::hypot(dx-ox,dy-oy),rise=dz-oz,pitch=hull.vehicleAim[p.vehicleSeat][1];
    const float drop=d*std::tan(pitch)-rise;
    if(d<0.5f||!(drop>0.01f)||!std::isfinite(drop))return "Out of range";
    const float speedXY=std::sqrt(kIgbGravity*d*d/(2.f*drop));
    if(!std::isfinite(speedXY)||speedXY<=0)return "Out of range";
    IgbCannonShot shot;shot.owner=p.guid;shot.hull=hull.guid;shot.spell=spell;shot.mapId=hull.mapId;shot.instanceId=hull.instanceId;
    shot.x=dx;shot.y=dy;shot.z=dz;shot.remainingMs=std::clamp(uint32_t(d/speedXY*1000.f),1u,10000u);
    shot.shipEntry=hull.entry==36838u?37215u:37540u;
    if(script==30) {
        shot.damage=1500;shot.school=1; // 69400 / 70173 effect 0 (BasePoints 1499 + 1d1)
        hull.vehiclePower=std::min(maxHeat,hull.vehiclePower+smartRoll(6,10)); // OnCast's ENERGIZE CalcValue (5 + 1d5)
        if(hull.vehiclePower>=100) { // Overheat 69487, SAY_OVERHEAT to the first passenger
            heat.overheatMs=2500;heat.overheatTickMs=0;
            if(content->creatureText(hull.entry,0))smartSpeak(hull.guid,0,p.guid,players);
            LOG_INFO("[LOCAL_IGB] overheat cannon=",hull.guid," driver=",p.guid);
        }
    } else {
        const uint32_t left=hull.vehiclePower>=10?hull.vehiclePower-10:0u; // _energyLeft at OnCast, before TakePower's 10
        shot.damage=uint32_t(std::min<uint64_t>(1000u+uint64_t(left)*left*8u,1000000u));shot.school=4; // 69402 / 70175 (999 + 1d1)
        hull.vehiclePower=0; // AfterCast: SetPower(POWER_ENERGY, 0)
    }
    igbCannonShots.push_back(shot);
    LOG_INFO("[LOCAL_IGB] fire cannon=",hull.guid," spell=",spell," flightMs=",shot.remainingMs," damage=",shot.damage," heat=",hull.vehiclePower);
    return nullptr;
}
void igbCannonImpact(const IgbCannonShot& shot,const std::vector<LocalRealmPlayer*>& players) {
    auto* owner=player(shot.owner,players);auto* hull=npc(shot.hull);
    if(!owner||!hull||hull->dead)return;
    std::vector<uint64_t> enemies,ships;
    for(const auto& m:npcs) {
        if(m.dead||!m.health||m.npcDespawned||m.npcUnsummoned||m.mapId!=shot.mapId||m.instanceId!=shot.instanceId)continue;
        if(m.entry==shot.shipEntry&&localVehicleAreaContains(shot.x,shot.y,shot.z,m.x,m.y,m.z,200.f)){ships.push_back(m.guid);continue;}
        if(!m.vehicleId&&!m.transportEntry&&vehicleScriptEnemy(*hull,owner,m)&&localVehicleAreaContains(shot.x,shot.y,shot.z,m.x,m.y,m.z,8.f))enemies.push_back(m.guid);
    }
    std::sort(enemies.begin(),enemies.end());std::sort(ships.begin(),ships.end()); // the same order on every peer
    for(const auto guid:enemies)if(auto* m=npc(guid);m&&!m->dead)if(auto* h=npc(shot.hull);h&&!h->dead)
        damageNpcByVehicle(*m,*h,*owner,shot.damage,shot.spell,shot.school,players);
    for(const auto guid:ships)if(auto* m=npc(guid);m&&!m->dead)if(auto* h=npc(shot.hull);h&&!h->dead)
        damageNpcByVehicle(*m,*h,*owner,shot.damage,shot.spell,shot.school,players);
    LOG_INFO("[LOCAL_IGB] impact cannon=",shot.hull," spell=",shot.spell," enemies=",enemies.size()," ships=",ships.size());
}
bool igbCannonTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false;
    std::vector<IgbCannonShot> due;
    for(auto& shot:igbCannonShots) {
        if(shot.remainingMs<=elapsedMs){due.push_back(shot);shot.remainingMs=0;}else shot.remainingMs-=elapsedMs;
    }
    std::erase_if(igbCannonShots,[](const auto& s){return !s.remainingMs;});
    for(const auto& shot:due){igbCannonImpact(shot,players);changed=true;}
    std::erase_if(igbCannonHeat,[&](const auto& h){const auto* n=npc(h.first);return !n||n->dead;});
    for(auto& n:npcs) {
        if(!localIgbCannonHull(n.entry)||n.dead||!n.health||n.npcDespawned)continue;
        auto& heat=igbCannonHeat[n.guid];
        for(heat.drainMs+=elapsedMs;heat.drainMs>=1000;heat.drainMs-=1000) // Heat Drain's 69471: 1 heat, or the cast fails
            if(n.vehiclePower>=1){--n.vehiclePower;changed=true;}
        if(heat.overheatMs) {
            const uint32_t run=std::min(elapsedMs,heat.overheatMs);
            for(heat.overheatTickMs+=run;heat.overheatTickMs>=250;heat.overheatTickMs-=250) // Overheat's 69488: 10 heat
                if(n.vehiclePower>=10){n.vehiclePower-=10;changed=true;}
            heat.overheatMs-=run;
            if(!heat.overheatMs){heat.overheatTickMs=0;changed=true;}
        }
    }
    return changed;
}
