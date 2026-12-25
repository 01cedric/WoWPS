// Possession (SPELL_AURA_MOD_POSSESS, the SUMMON_CATEGORY_PUPPET summons; Unit::SetCharmedBy with
// CHARM_TYPE_POSSESS, Puppet::InitSummon). Included inside LocalGameplay::Impl.
//
// The reference leaves the possessor's body where it stands, hands its client the possessed unit's movement and
// action bar (the unit's creature_template_spell spells, CharmInfo::InitPossessCreateSpells) and removes the unit's
// own AI (PossessedAI) until the charm ends. The realm has no far sight and no detached body, so a possession is
// carried by the vehicle seat machinery: the possessed creature becomes a one-seat hull the character drives
// (LocalAction::EnterVehicle, moveVehicle, the vehicle ability bar of vehiclekits.idx - kit id
// kLocalPossessVehicleBit | entry for a creature that is no vehicle), and the character returns to the spot the
// possession began at when it ends. Deviations: the character's body travels with the possessed creature; the
// creature keeps its buffs, scripts and casts but selects no victim of its own (no pet attack command).
static constexpr uint32_t kLocalPossessVehicleBit=0x40000000u;
struct Possession {
    uint64_t player=0,npc=0;
    uint32_t spell=0,remainingMs=0,graceMs=0,phaseMask=0;
    bool timed=false,boarded=false,summoned=false,syntheticVehicle=false,ended=false;
    uint32_t originMap=0,originInstance=0;
    float originX=0,originY=0,originZ=0,originO=0;
    uint8_t reactState=255;
    float speedFactor=1.f; // the allowance's multiple of the vehicles' 7 yd/s (a flying puppet's speed auras)
    // a scripted flight the creature makes before the possessor steers it (its SmartAI WAYPOINT_START): the possessor
    // cannot move it meanwhile (SET_ROOTED / the spline).
    struct Point { float x,y,z; };
    std::vector<Point> path; size_t pathNode=0; uint32_t holdMs=0; float pathSpeed=0;
    bool nitrousBoost=false; // 4.1814 the Steam Tonk's Nitrous Boost (27746) holds
};
std::vector<Possession> possessions;         // the possessions in force
std::vector<Possession> pendingPossessEnds;  // ended ones, settled by LocalGameplay::settlePendingScriptKills
const Possession* possessionOf(uint64_t player) const {
    for(const auto& e:possessions)if(e.player==player)return &e;
    return nullptr;
}
/// The phase a possession's own aura adds (The Eye of Acherus 51852: SPELL_AURA_PHASE 2).
uint32_t possessPhaseMask(uint64_t player) const {
    uint32_t mask=0;
    for(const auto& e:possessions)if(e.player==player)mask|=e.phaseMask;
    return mask;
}
/// Unit::SetCharmedBy(charmer, CHARM_TYPE_POSSESS): the creature stops (its threat and victim go, REACT_PASSIVE), the
/// character takes its one seat. `durationMs` 0: until the creature dies, the character leaves or a script ends it.
bool possessStart(const LocalRealmPlayer& p,LocalRealmNpc& m,uint32_t spell,uint32_t durationMs,bool summoned,uint32_t phaseMask) {
    if(m.dead||!m.health||m.npcDespawned||m.npcUnsummoned||m.npcPossessedBy||p.dead||p.ghost||p.vehicleGuid||p.flight.active||p.transportEntry||
       possessionOf(p.guid)||possessions.size()>=64||pendingVehicleBoards.size()>=64)return false;
    Possession e;e.player=p.guid;e.npc=m.guid;e.spell=spell;e.remainingMs=durationMs;e.timed=durationMs!=0;e.summoned=summoned;e.phaseMask=phaseMask;
    e.originMap=p.mapId;e.originInstance=p.instanceId;e.originX=p.x;e.originY=p.y;e.originZ=p.z;e.originO=p.orientation;
    e.reactState=m.npcReactState;
    if(!m.vehicleId) {
        m.vehicleId=kLocalPossessVehicleBit|m.entry;m.vehicleSeatCount=1;m.vehicleControllerSeat=0;m.vehicleSeatOffsets={};
        e.syntheticVehicle=true;
        if(const auto* kit=content->vehicleKitFor(m.vehicleId,localVehicleBarEntry(m))){m.vehiclePower=kit->maxPower;m.vehicleCooldownMs={};m.vehicleGlobalCooldownMs=0;m.vehicleRegenRemainder=0;}
    }
    // The Eye of Acherus (28511): its SmartAI - rooted and its visual at JustSummoned, 6 s later Eye of Acherus Flight
    // (Boost) (51923: +400 % run speed) and 1 s later the path 2851100 (waypoints) down to New Avalon; at its point 3
    // rooted for 2 s while Eye of Acherus Flight (51890: flying, +280 % mounted flight speed) replaces the boost. Its
    // two text lines are not carried.
    if(m.entry==28511u) {
        e.holdMs=7000;e.pathSpeed=8.f*5.f;e.speedFactor=3.8f;
        e.path={{2341.57f,-5672.8f,538.394f},{1957.4f,-5844.11f,273.867f},{1758.01f,-5876.78f,166.867f}};
    }
    m.npcPossessedBy=p.guid;m.npcReactState=0;
    npcCancelChannelOrCast(m);m.targetGuid=0;m.threat={};m.talkEngaged=false;m.smartCombatStopped=true;
    possessions.push_back(e);
    pendingVehicleBoards.push_back({p.guid,m.guid});
    regionTimer=1;
    LOG_INFO("[LOCAL_POSSESS] start player=",p.guid," npc=",m.guid," entry=",m.entry," spell=",spell," ms=",durationMs," summoned=",summoned?1:0);
    return true;
}
/// The charm's removal (Unit::RemoveCharmedBy): settled after the tick, where the character leaves the seat.
void possessEndRequest(uint64_t player) {
    for(auto& e:possessions)if(e.player==player)e.ended=true;
}
bool possessTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    bool changed=tonkMineTick(elapsedMs,players); // 4.1814
    for(size_t i=0;i<possessions.size();) {
        auto& e=possessions[i];
        const auto* p=player(e.player,players);const auto* m=npc(e.npc);
        if(!p){++i;continue;} // an absent character keeps its possession record until it is back (the rider code detaches it)
        if(!m||m->dead||!m->health||m->npcDespawned||m->npcUnsummoned)e.ended=true;
        else if(!e.boarded) {
            if(p->vehicleGuid==e.npc)e.boarded=true;
            else {e.graceMs+=elapsedMs;if(e.graceMs>3000)e.ended=true;} // the seat was refused (combat, a busy character)
        } else if(p->vehicleGuid!=e.npc)e.ended=true; // the character left (LocalAction::ExitVehicle, a forced detach)
        if(e.timed&&!e.ended){if(e.remainingMs>elapsedMs)e.remainingMs-=elapsedMs;else e.ended=true;}
        if(!e.ended&&m&&(e.holdMs||e.pathNode<e.path.size()))if(auto* hull=npc(e.npc)) {
            if(e.holdMs){e.holdMs-=std::min(e.holdMs,elapsedMs);}
            else {
                const auto& to=e.path[e.pathNode];
                const float dx=to.x-hull->x,dy=to.y-hull->y,dz=to.z-hull->z,length=std::sqrt(dx*dx+dy*dy+dz*dz);
                const float step=e.pathSpeed*float(elapsedMs)/1000.f;
                if(length<=step||length<0.001f) {
                    hull->x=to.x;hull->y=to.y;hull->z=to.z;
                    if(++e.pathNode==e.path.size())e.holdMs=2000; // the last point's 2 s rooted
                } else {hull->x+=dx/length*step;hull->y+=dy/length*step;hull->z+=dz/length*step;hull->orientation=std::atan2(dy,dx);}
                hull->homeX=hull->x;hull->homeY=hull->y;hull->homeZ=hull->z;
            }
            changed=true;
        }
        if(!e.ended){++i;continue;}
        LOG_INFO("[LOCAL_POSSESS] end player=",e.player," npc=",e.npc," spell=",e.spell," boarded=",e.boarded?1:0);
        pendingPossessEnds.push_back(e);
        possessions.erase(possessions.begin()+std::ptrdiff_t(i));changed=true;
    }
    return changed;
}
/// Whether the possessor may steer the creature now (its scripted flight and holds are done).
bool possessSteerable(uint64_t hull) const {
    for(const auto& e:possessions)if(e.npc==hull)return !e.holdMs&&e.pathNode>=e.path.size();
    return true;
}
float possessSpeedFactor(uint64_t hull) const {
    for(const auto& e:possessions)if(e.npc==hull)return e.speedFactor*(e.nitrousBoost?1.5f:1.f); // 4.1814 Nitrous Boost: MOD_INCREASE_SPEED 50
    return 1.f;
}
// ---- 4.1814 the Darkmoon Faire's Steam Tonks (npc_steam_tonk 19405, the Tonk Control Consoles' Using Steam Tonk Controller 45257) ----
// Their bar (creature_template_spell): Cannon 24933 - SCHOOL_DAMAGE 18-22 at TARGET_UNIT_CONE_ENTRY, its condition the Steam
// Tonks (19405), radius 20 yd, spell_cone 7 degrees; Drop Mine 25024 - the Tonk Mine (15368, SummonProperties 64: a wild
// summon of its own faction, 60 s) at the tonk; Nitrous Boost 27746 - MOD_INCREASE_SPEED 50 on the tonk, no duration
// (the periodic trigger beside it names no spell). The mine's SmartAI casts Detonation (25099: 35-45 fire at
// TARGET_DEST_CASTER + TARGET_UNIT_DEST_AREA_ENTRY, the Steam Tonks within 2 yd) 3 s after it stands, then despawns.
// NOT kept: Cannon's 20 yd/s travel time (it lands at once), Drop Mine's 30 and Nitrous Boost's 10 mana (the possession
// bars hold no power), the caster's leeway radius.
static constexpr uint32_t kLocalSteamTonk=19405,kLocalTonkMine=15368,kLocalTonkCannon=24933,kLocalTonkDropMine=25024,
    kLocalTonkNitrousBoost=27746,kLocalTonkDetonation=25099,kLocalTonkMineDurationMs=60000,kLocalTonkMineFuseMs=3000;
struct TonkMine { uint64_t mine=0,owner=0; uint32_t fuseMs=0; };
std::vector<TonkMine> tonkMines;
/// Detonation's hit: the living Steam Tonks within `radius` of the point take the school damage from `attacker`.
void tonkSplash(LocalRealmNpc& attacker,LocalRealmPlayer& owner,float x,float y,float z,float radius,uint32_t low,uint32_t high,
                uint32_t spell,uint8_t school,const std::vector<LocalRealmPlayer*>& players) {
    std::vector<uint64_t> hit;
    for(const auto& m:npcs)if(m.entry==kLocalSteamTonk&&!m.dead&&m.health&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==attacker.mapId&&
                              m.instanceId==attacker.instanceId&&distance2(x,y,z,m.x,m.y,m.z)<=radius*radius)hit.push_back(m.guid);
    const uint64_t from=attacker.guid;
    for(const auto id:hit) {
        auto* victim=npc(id);auto* source=npc(from);
        if(!victim||!source||source->dead)break;
        damageNpcByVehicle(*victim,*source,owner,low+meleeRoll(high-low),spell,school,players);
    }
}
/// The mines' fuse: Detonation 3 s after the mine stands - carried here only when the realm's decoder does not run 25099
/// itself (the 4.1702 rule: a port never applies an admitted spell twice); the mine's own despawn row stays its SmartAI's.
bool tonkMineTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    if(tonkMines.empty())return false;
    const auto* detonation=npcResolveSpell(kLocalTonkDetonation);
    const bool decoded=detonation&&npcSpellUsable(detonation);
    for(size_t i=0;i<tonkMines.size();) {
        auto& t=tonkMines[i];
        if(t.fuseMs>elapsedMs){t.fuseMs-=elapsedMs;++i;continue;}
        const auto mine=t.mine;const auto owner=t.owner;
        tonkMines.erase(tonkMines.begin()+std::ptrdiff_t(i));
        auto* m=npc(mine);auto* p=player(owner,players);
        if(decoded||!m||m->dead||m->npcDespawned||m->npcUnsummoned||!p)continue;
        tonkSplash(*m,*p,m->x,m->y,m->z,2.f,35u,45u,kLocalTonkDetonation,4u,players);
        LOG_INFO("[LOCAL_POSSESS] tonk mine detonation owner=",owner," mine=",mine);
    }
    return false;
}
/// The creature after the charm: its own react state and seat fields again; a puppet summon goes
/// (Puppet::RemoveFromWorld), any other creature keeps living under its own AI.
void possessRelease(const Possession& e) {
    auto* m=npc(e.npc);if(!m)return;
    m->npcPossessedBy=0;m->npcReactState=e.reactState;
    if(e.syntheticVehicle){m->vehicleId=0;m->vehicleSeatCount=0;m->vehicleControllerSeat=0;}
    if(e.summoned&&!m->dead&&!m->npcDespawned&&!m->npcUnsummoned){m->npcDespawnPending=true;m->npcDespawnDelayMs=1;m->npcDespawnRespawnSeconds=0;}
}
// ---- the possessed creatures' scripted bar spells (hitEntry kLocalVehicleNpcCastAbility, creditEntry 2) ----
struct PossessCreditSpot { uint32_t entry; uint32_t mapId; float x,y,z; };
/// spell_q12641_death_comes_from_on_high (51858, the tick of Siphon of Acherus 51859 after its 6 s channel): the New
/// Avalon building the Eye stands at (TARGET_UNIT_NEARBY_ENTRY within 45 yd; the phase-2 triggers' creature rows) -
/// the Forge / Town Hall / Scarlet Hold / Chapel credit (KILL_CREDIT2 for the master).
static constexpr PossessCreditSpot kLocalSiphonOfAcherusSpots[]={
    {28525u,609u,1814.59f,-5988.65f,125.5f},{28543u,609u,1590.81f,-5731.66f,143.87f},
    {28542u,609u,1651.21f,-5994.67f,133.58f},{28544u,609u,1385.93f,-5702.06f,146.31f}};
/// spell_q10720_the_smallest_creature (Poison Keg 38629, SCRIPT_EFFECT at TARGET_UNIT_NEARBY_ENTRY within 10 yd):
/// KilledMonsterCredit of the keg trigger hit (their creature rows).
static constexpr PossessCreditSpot kLocalPoisonKegSpots[]={
    {22356u,530u,3467.9f,5847.08f,5.26f},{22367u,530u,3388.65f,5843.18f,2.95f},{22368u,530u,3574.68f,5809.42f,2.93f}};
/// 4.1760 Fill Moonwell Water (29992, the Robotron 3000's bar: RequiresSpellFocus 1371, CREATE_ITEM 23670 at
/// TARGET_UNIT_MASTER): the Thalanaar Moonwell's focus object (181632, its focus radius 5 yd).
static constexpr PossessCreditSpot kLocalThalanaarMoonwellSpots[]={{181632u,1u,-4512.47f,-782.202f,-41.5776f}};
/// 4.1760 Scavenge (44422, the Rock Falcon's bar: ACTIVATE_OBJECT at a Fjord Hawk Egg within 5 yd - its conditions -
/// and TRIGGER_SPELL 44437: CREATE_ITEM Fjord Hawk Egg 34123 at TARGET_UNIT_MASTER): the eggs' spawns (gameobject rows).
static constexpr PossessCreditSpot kLocalFjordHawkEggSpots[]={
    {186946u,571u,559.972f,-6103.84f,293.416f},
    {186946u,571u,466.411f,-6104.29f,249.914f},
    {186946u,571u,509.486f,-6098.01f,291.996f},
    {186946u,571u,535.635f,-6106.88f,251.021f},
    {186946u,571u,522.453f,-6164.12f,75.9355f},
    {186946u,571u,565.645f,-6168.58f,74.9989f},
    {186946u,571u,592.994f,-6111.05f,239.277f},
    {186946u,571u,533.775f,-6132.44f,141.247f},
    {186946u,571u,630.775f,-6143.76f,159.451f},
    {186946u,571u,437.918f,-6138.56f,170.189f},
    {186946u,571u,490.109f,-6141.55f,140.869f},
    {186946u,571u,352.848f,-6034.29f,294.848f},
    {186946u,571u,366.45f,-6065.84f,251.256f},
    {186946u,571u,350.966f,-6067.79f,200.969f},
    {186946u,571u,357.015f,-6111.49f,93.499f},
    {186946u,571u,389.857f,-6107.33f,185.417f},
    {186946u,571u,315.661f,-6069.47f,81.0082f},
    {186946u,571u,401.569f,-6084.f,291.505f},
    {186946u,571u,407.539f,-6107.58f,240.968f}};
/// 4.1760 the eggs a Scavenge activated (GAMEOBJECT_TYPE_CHEST: the egg's SmartGameObjectAI sets its loot state and it
/// comes back after its spawntimesecs 300): spot index -> realm time it is takeable again. Deviation: the egg is not hidden.
std::vector<std::pair<uint32_t,double>> possessTakenEggs;
/// 4.1992 Harvest Blight Crystal (52245, the Blight Geist 28750's bar while the Scepter of Suggestion's Charm Geist 52244
/// holds it): the Crystallized Blight objects (190716 / 190939 / 190940; their 61 gameobject rows, spawntimesecs 300) its
/// SmartAI SPELLHIT rows store within 25 yd (SMART_TARGET_GAMEOBJECT_DISTANCE) and walk to.
static constexpr PossessCreditSpot kLocalBlightCrystalSpots[]={
    {190939u,571u,6158.31f,-2063.39f,586.759f}, {190939u,571u,6181.8f,-1965.04f,586.759f}, {190939u,571u,6221.15f,-2034.72f,586.759f}, {190939u,571u,6099.17f,-2071.51f,484.782f},
    {190939u,571u,6095.57f,-2065.07f,484.782f}, {190939u,571u,6095.52f,-2071.23f,484.782f}, {190939u,571u,6226.33f,-1983.07f,461.301f}, {190939u,571u,6209.73f,-2059.1f,461.301f},
    {190939u,571u,6226.66f,-2032.45f,586.759f}, {190939u,571u,6129.42f,-2000.87f,586.759f}, {190939u,571u,6122.4f,-2013.77f,586.759f}, {190939u,571u,6159.94f,-2068.91f,586.759f},
    {190939u,571u,6151.38f,-2029.41f,232.324f}, {190939u,571u,6164.51f,-1979.12f,231.909f}, {190939u,571u,6147.42f,-2041.34f,231.482f}, {190939u,571u,6202.3f,-2042.37f,231.356f},
    {190939u,571u,6239.16f,-2025.4f,233.832f}, {190939u,571u,6135.41f,-1971.28f,233.903f}, {190939u,571u,6150.15f,-2073.04f,234.681f}, {190939u,571u,6193.92f,-2055.64f,231.362f},
    {190939u,571u,6166.08f,-1950.74f,234.474f}, {190940u,571u,6222.2f,-1978.31f,461.301f}, {190940u,571u,6128.01f,-2057.02f,461.301f}, {190940u,571u,6209.45f,-2068.95f,461.301f},
    {190940u,571u,6140.84f,-1976.21f,461.301f}, {190940u,571u,6134.58f,-2053.08f,461.301f}, {190940u,571u,6189.19f,-1966.41f,586.759f}, {190940u,571u,6127.44f,-2041.94f,461.301f},
    {190940u,571u,6136.42f,-1971.03f,461.301f}, {190940u,571u,6215.88f,-1983.59f,461.301f}, {190940u,571u,6140.85f,-1966.48f,461.301f}, {190940u,571u,6125.74f,-2002.21f,586.759f},
    {190940u,571u,6092.97f,-2058.19f,484.782f}, {190940u,571u,6174.28f,-2066.97f,586.759f}, {190940u,571u,6176.85f,-1968.44f,586.759f}, {190940u,571u,6200.06f,-1995.64f,231.427f},
    {190940u,571u,6145.17f,-1997.69f,231.551f}, {190940u,571u,6113.2f,-2033.41f,233.457f}, {190716u,571u,6123.76f,-2052.93f,461.301f}, {190716u,571u,6221.85f,-1992.62f,461.301f},
    {190716u,571u,6120.29f,-2047.41f,461.301f}, {190716u,571u,6146.78f,-1964.03f,461.301f}, {190716u,571u,6125.74f,-2017.3f,586.759f}, {190716u,571u,6213.08f,-2063.91f,461.301f},
    {190716u,571u,6150.46f,-1969.72f,461.301f}, {190716u,571u,6096.03f,-2060.32f,484.782f}, {190716u,571u,6101.65f,-2074.99f,484.782f}, {190716u,571u,6203.82f,-2070.95f,461.301f},
    {190716u,571u,6200.57f,-2064.53f,461.301f}, {190716u,571u,6170.62f,-2070.64f,586.759f}, {190716u,571u,6092.44f,-2062.89f,484.782f}, {190716u,571u,6191.54f,-1971.6f,586.759f},
    {190716u,571u,6205.48f,-2028.64f,231.68f}, {190716u,571u,6136.82f,-2044.08f,231.609f}, {190716u,571u,6193.92f,-2055.64f,231.362f}, {190716u,571u,6189.21f,-2072.66f,233.603f},
    {190716u,571u,6130.4f,-1993.24f,231.775f}, {190716u,571u,6193.14f,-1976.21f,231.461f}, {190716u,571u,6199.99f,-1964.74f,233.158f}, {190716u,571u,6164.69f,-2050.91f,231.945f},
    {190716u,571u,6213.87f,-2060.75f,232.611f}};
/// the crystals a harvest deactivated (list 2875000's SET_LOOT_STATE GO_JUST_DEACTIVATED: back after the 300 s): index -> time.
std::vector<std::pair<uint32_t,double>> possessTakenBlightCrystals;
/// 4.1993 npc_deaths_door_fell_cannon_target_bunny (zone_blades_edge_mountains.cpp:57-171): the two Death's Door Fel Cannon
/// Target Bunnies (22495; creature rows 78947 / 78948, beside the South Warp-Gate 22472 and the North Warp-Gate 22471) and,
/// per bunny, the Artillery on the Warp-Gate hits its SpellHit counts: the first hit's possessor and cannon, the count.
struct FelCannonTarget { float x,y,z; uint32_t credit; };
static constexpr FelCannonTarget kLocalFelCannonTargets[]={{1978.12f,5319.37f,162.545f,22504u},{2191.69f,5478.57f,160.826f,22503u}};
struct FelCannonCount { uint64_t player=0,cannon=0; uint32_t count=0; };
FelCannonCount felCannonCounts[std::size(kLocalFelCannonTargets)];
/// 4.1971 spell_q10612_10613_the_fel_and_the_furious (Destroy Deathforged Infernal 38055, the Fel Reaver Sentinel's bar): the
/// Deathforged Infernal objects (184979; their 210 gameobject rows, map 530, spawntimesecs 120) - each one the script reaches
/// is GO_JUST_DEACTIVATED (gone until its respawn) and gives its master KilledMonsterCredit(21959).
struct PossessSpot { float x,y,z; };
static constexpr PossessSpot kLocalDeathforgedInfernalSpots[]={
    {-2750.14f,2138.42f,116.052f}, {-2749.67f,2117.25f,116.094f}, {-2715.97f,2106.96f,116.113f}, {-2749.15f,2061.39f,116.113f},
    {-2733.55f,2083.09f,116.121f}, {-2749.91f,2083.2f,116.121f}, {-2766.64f,2082.37f,116.126f}, {-2766.51f,2093.34f,116.127f},
    {-2749.76f,2072.12f,116.185f}, {-2733.45f,2049.27f,116.327f}, {-2733.29f,2059.86f,116.51f}, {-2749.49f,2039.4f,116.755f},
    {-2683.53f,2093.5f,116.787f}, {-2750.22f,2104.64f,117.114f}, {-2700.19f,2118.86f,117.192f}, {-2683.94f,2108.3f,117.225f},
    {-2683.98f,2117.69f,117.225f}, {-2684.27f,2082.26f,117.225f}, {-2684.32f,2060.45f,117.225f}, {-2684.38f,2071.9f,117.225f},
    {-2684.98f,2050.07f,117.225f}, {-2699.94f,2049.93f,117.225f}, {-2699.97f,2071.41f,117.225f}, {-2699.98f,2130.45f,117.225f},
    {-2699.98f,2094.06f,117.225f}, {-2699.99f,2082.91f,117.225f}, {-2700.02f,2060.66f,117.225f}, {-2700.14f,2108.18f,117.225f},
    {-2700.18f,2038.58f,117.225f}, {-2716.22f,2139.36f,117.225f}, {-2716.63f,2129.81f,117.225f}, {-2717.52f,2039.22f,117.225f},
    {-2717.54f,2094.53f,117.225f}, {-2717.98f,2060.81f,117.225f}, {-2718.23f,2051.14f,117.225f}, {-2718.27f,2083.31f,117.225f},
    {-2718.27f,2072.28f,117.225f}, {-2733.23f,2104.24f,117.225f}, {-2733.32f,2038.49f,117.225f}, {-2733.37f,2128.4f,117.225f},
    {-2733.44f,2116.1f,117.225f}, {-2733.51f,2094.51f,117.225f}, {-2733.57f,2072.26f,117.225f}, {-2749.85f,2128.43f,117.225f},
    {-2750.01f,2049.44f,117.225f}, {-2750.42f,2094.66f,117.225f}, {-2766.46f,2116.61f,117.225f}, {-2766.6f,2104.41f,117.225f},
    {-2766.73f,2129.12f,117.225f}, {-2766.6f,2137.39f,117.226f}, {-2717.17f,2117.92f,117.235f}, {-2733.28f,2139.11f,117.238f},
    {-2684.39f,2039.61f,117.448f}, {-2617.67f,2650.46f,74.037f}, {-2618.45f,2539.72f,74.084f}, {-2617.12f,2607.38f,74.096f},
    {-2633.12f,2650.88f,74.196f}, {-2632.63f,2618.96f,74.197f}, {-2649.33f,2563.91f,74.197f}, {-2649.58f,2517.05f,74.198f}, {-2680.23f,2626.32f,74.204f},
    {-2633.57f,2515.61f,74.206f}, {-2666.67f,2528.7f,74.222f}, {-2617.55f,2640.47f,74.246f}, {-2632.86f,2586.7f,74.434f}, {-2680.59f,2615.58f,74.575f},
    {-2618.02f,2564.75f,74.739f}, {-2617.63f,2576.12f,74.764f}, {-2666.46f,2564.75f,74.855f}, {-2666.36f,2576.1f,74.924f}, {-2649.29f,2650.26f,74.924f},
    {-2617.43f,2629.57f,74.925f}, {-2617.84f,2618.62f,74.925f}, {-2632.5f,2630.54f,74.925f}, {-2632.56f,2640.99f,74.925f}, {-2632.7f,2609.45f,74.925f},
    {-2649.16f,2596.55f,74.925f}, {-2649.16f,2629.34f,74.925f}, {-2649.28f,2639.93f,74.925f}, {-2666.26f,2637.5f,74.925f}, {-2666.32f,2627.34f,74.925f},
    {-2666.43f,2605.87f,74.925f}, {-2666.56f,2616.49f,74.925f}, {-2666.59f,2596.14f,74.925f}, {-2666.61f,2650.02f,74.925f}, {-2680.63f,2637.09f,74.925f},
    {-2681.59f,2648.71f,74.925f}, {-2648.77f,2586.72f,74.925f}, {-2666.69f,2586.43f,74.925f}, {-2649.26f,2618.3f,74.925f}, {-2649.32f,2607.47f,74.925f},
    {-2679.73f,2575.56f,74.925f}, {-2617.01f,2587.36f,74.925f}, {-2617.22f,2598.45f,74.925f}, {-2618.21f,2553.41f,74.925f}, {-2632.54f,2598.43f,74.925f},
    {-2632.58f,2550.56f,74.925f}, {-2632.78f,2564.51f,74.925f}, {-2633.19f,2575.3f,74.925f}, {-2633.51f,2538.87f,74.925f}, {-2633.67f,2527.57f,74.925f},
    {-2648.8f,2528.1f,74.925f}, {-2648.91f,2539.1f,74.925f}, {-2648.91f,2575.67f,74.925f}, {-2666.38f,2539.36f,74.925f}, {-2666.68f,2551.4f,74.925f},
    {-2680.09f,2564.96f,74.925f}, {-2680.36f,2604.46f,74.925f}, {-2680.42f,2585.71f,74.925f}, {-2680.42f,2595.48f,74.925f}, {-2680.7f,2552.48f,74.925f},
    {-2680.76f,2540.06f,74.925f}, {-2648.44f,2550.63f,74.925f}, {-2780.7f,2339.66f,92.093f}, {-2752.44f,2349.84f,92.119f}, {-2733.24f,2428.62f,92.123f},
    {-2750.85f,2406.1f,92.132f}, {-2781.75f,2269.93f,92.135f}, {-2752.94f,2340.57f,92.143f}, {-2781.08f,2294.76f,92.159f}, {-2779.94f,2316.58f,92.162f},
    {-2716.44f,2459.64f,92.162f}, {-2717.29f,2449.5f,92.162f}, {-2749.59f,2480.54f,92.162f}, {-2780.86f,2439.46f,92.162f}, {-2751.31f,2225.44f,92.162f},
    {-2781.3f,2281.58f,92.162f}, {-2751.32f,2381.83f,92.162f}, {-2752.31f,2284.23f,92.187f}, {-2780.94f,2450.35f,92.187f}, {-2751.03f,2236.65f,92.213f},
    {-2799.74f,2269.55f,92.274f}, {-2749.57f,2490.82f,92.288f}, {-2749.65f,2429.79f,92.312f}, {-2750.8f,2416.69f,92.318f}, {-2781.55f,2238.93f,92.377f},
    {-2780.72f,2305.97f,92.383f}, {-2752.46f,2294.56f,92.409f}, {-2781.73f,2460.78f,92.418f}, {-2752.1f,2361.42f,92.426f}, {-2780.49f,2406.02f,92.427f},
    {-2781.48f,2371.66f,92.519f}, {-2780.36f,2416.68f,92.552f}, {-2751.7f,2249.77f,92.608f}, {-2780.73f,2327.84f,92.646f}, {-2700.63f,2492.34f,92.66f},
    {-2780.83f,2383.64f,92.681f}, {-2781.41f,2470.23f,92.814f}, {-2766.72f,2418.33f,92.816f}, {-2752.44f,2316.31f,92.9f}, {-2781.79f,2350.85f,92.999f},
    {-2750.5f,2394.5f,93.029f}, {-2780.36f,2428.29f,93.107f}, {-2752.12f,2329.22f,93.192f}, {-2782.3f,2226.37f,93.203f}, {-2766.11f,2479.96f,93.208f},
    {-2716.67f,2470.67f,93.275f}, {-2752.61f,2305.44f,93.281f}, {-2766.4f,2215.28f,93.281f}, {-2766.63f,2238.05f,93.281f}, {-2782.79f,2215.19f,93.281f},
    {-2700.51f,2468.61f,93.281f}, {-2700.91f,2479.71f,93.281f}, {-2716.4f,2503.08f,93.281f}, {-2716.69f,2481.19f,93.281f}, {-2716.72f,2492.91f,93.281f},
    {-2732.59f,2502.45f,93.281f}, {-2733.1f,2480.98f,93.281f}, {-2733.18f,2461.36f,93.281f}, {-2733.32f,2493.07f,93.281f}, {-2733.36f,2440.86f,93.281f},
    {-2733.41f,2451.5f,93.281f}, {-2733.46f,2470.96f,93.281f}, {-2749.43f,2441.55f,93.281f}, {-2749.65f,2461.92f,93.281f}, {-2749.89f,2452.25f,93.281f},
    {-2750.34f,2470.91f,93.281f}, {-2751.1f,2371.38f,93.281f}, {-2751.12f,2213.45f,93.281f}, {-2766.0f,2260.54f,93.281f}, {-2766.0f,2469.92f,93.281f},
    {-2766.19f,2461.51f,93.281f}, {-2766.46f,2451.75f,93.281f}, {-2766.52f,2328.73f,93.281f}, {-2766.55f,2316.41f,93.281f}, {-2766.56f,2440.59f,93.281f},
    {-2766.6f,2429.2f,93.281f}, {-2766.61f,2372.1f,93.281f}, {-2766.62f,2395.76f,93.281f}, {-2766.65f,2226.79f,93.281f}, {-2766.68f,2270.36f,93.281f},
    {-2766.69f,2362.64f,93.281f}, {-2766.69f,2305.76f,93.281f}, {-2766.72f,2341.02f,93.281f}, {-2766.73f,2383.82f,93.281f}, {-2766.75f,2282.8f,93.281f},
    {-2766.8f,2250.72f,93.281f}, {-2766.81f,2295.31f,93.281f}, {-2766.82f,2407.71f,93.281f}, {-2767.0f,2351.3f,93.281f}, {-2780.18f,2395.6f,93.281f},
    {-2781.08f,2259.36f,93.281f}, {-2781.24f,2362.49f,93.281f}, {-2781.39f,2250.28f,93.281f}, {-2799.27f,2249.67f,93.281f}, {-2799.78f,2216.63f,93.281f},
    {-2799.86f,2238.58f,93.281f}, {-2799.89f,2260.72f,93.281f}, {-2799.9f,2226.72f,93.281f}, {-2799.92f,2204.2f,93.281f}};
std::vector<std::pair<uint32_t,double>> possessTakenInfernals;
/// 4.1760 a possessed creature's CREATE_ITEM at TARGET_UNIT_MASTER: the item into the possessor's bags
/// (Player::StoreNewItem; a full bag keeps it back) and its quest objectives.
bool possessCreateForMaster(LocalRealmPlayer& p,uint32_t item) {
    if(!content||!content->item(item))return false;
    const bool stored=addItem(p,*content,item,1);
    if(stored)questStatus(p,*content);
    LOG_INFO("[LOCAL_POSSESS] create player=",p.guid," item=",item," stored=",stored?1:0);
    return stored;
}
// ---- P15 the Crashin' Thrashin' Racers (Winter Veil toys: the controllers' puppets, red 27664 / blue 40281) ----
// Racer Rocket Slam (49297, spell_winter_veil_racer_rocket_slam: both effects prevented): the first blue racer within 30 yd in
// line ahead of the caster (Unit::HasInLine, 1 yd wide), else the first red one; with one the caster charges to it (Racer
// Charge to Object 49302) and slams it (Racer Slam Hit 49324 -> 49325, spell_winter_veil_racer_slam_hit: the hit racer
// explodes - despawned 3 s later - and the slammer's Racer Kill Counter 49444 stacks while the hit racer's owner's goes);
// without one it charges 30 yd straight ahead (to the ground there).
// NOT kept: the death visual and flames, the charge's travel time (the racer is moved at once), the kill counter (an
// achievement criterion the script itself leaves out: "ADD ACCESSOR").
static constexpr uint32_t kLocalRedRacer=27664,kLocalBlueRacer=40281,kLocalRacerRocketSlam=49297;
bool racerRocketSlam(LocalRealmPlayer& p,LocalRealmNpc& hull) {
    LocalRealmNpc* target=nullptr;
    const float c=std::cos(hull.orientation),s=std::sin(hull.orientation);
    for(const uint32_t entry:{kLocalBlueRacer,kLocalRedRacer}) {
        for(auto& m:npcs) {
            if(m.entry!=entry||m.guid==hull.guid||m.dead||!m.health||m.npcDespawned||m.npcUnsummoned||m.mapId!=hull.mapId||m.instanceId!=hull.instanceId)continue;
            const float dx=m.x-hull.x,dy=m.y-hull.y;
            if(dx*dx+dy*dy>30.f*30.f)continue;
            const float ahead=dx*c+dy*s,side=-dx*s+dy*c;
            if(ahead>0.f&&std::fabs(side)<=1.f){target=&m;break;}
        }
        if(target)break;
    }
    if(target) {
        const float dx=target->x-hull.x,dy=target->y-hull.y,len=std::sqrt(dx*dx+dy*dy);
        if(len>1.f){hull.x=target->x-dx/len;hull.y=target->y-dy/len;hull.z=target->z;}
        target->npcDespawnPending=true;target->npcDespawnDelayMs=3000;target->npcDespawnRespawnSeconds=0;
        LOG_INFO("[LOCAL_POSSESS] racer slam player=",p.guid," racer=",hull.guid," hit=",target->guid);
    } else {
        const float tx=hull.x+30.f*c,ty=hull.y+30.f*s;
        hull.x=tx;hull.y=ty;hull.z=groundZ(hull.mapId,tx,ty,hull.z)+0.5f;
        LOG_INFO("[LOCAL_POSSESS] racer slam player=",p.guid," racer=",hull.guid," no target");
    }
    return true;
}
/// A ported bar spell of a possessed creature. Returns 0 done, 1 no target in range, 2 not a ported spell.
int possessAbility(LocalRealmPlayer& p,LocalRealmNpc& hull,uint32_t spellId,uint64_t target,const std::vector<LocalRealmPlayer*>& players) {
    const auto nearest=[&](const PossessCreditSpot* first,const PossessCreditSpot* last,float range)->const PossessCreditSpot* {
        const PossessCreditSpot* best=nullptr;float bestD=range*range;
        for(const auto* s=first;s!=last;++s)if(s->mapId==hull.mapId&&!hull.instanceId) {
            const float d=distance2(hull.x,hull.y,hull.z,s->x,s->y,s->z);if(d<=bestD){bestD=d;best=s;}
        }
        return best;};
    switch(spellId) {
        case 51859u:{ // Siphon of Acherus: the 6 s channel, then the building's credit
            const auto* spot=nearest(std::begin(kLocalSiphonOfAcherusSpots),std::end(kLocalSiphonOfAcherusSpots),45.f);
            if(!spot)return 1;
            pendingDelayedCredits.push_back({p.guid,spot->entry,6000});
            LOG_INFO("[LOCAL_POSSESS] siphon player=",p.guid," building=",spot->entry);
            return 0;}
        case 52694u: // Recall Eye of Acherus (spell_q12641_death_comes_from_on_high_recall_eye): The Eye of Acherus aura goes
            possessEndRequest(p.guid);return 0;
        case 38629u:{ // Poison Keg
            const auto* spot=nearest(std::begin(kLocalPoisonKegSpots),std::end(kLocalPoisonKegSpots),10.f);
            if(!spot)return 1;
            npcKillCredit(p,spot->entry);return 0;}
        case 59576u:return possessBurstAtTheSeams(p,hull,players)?0:1;
        case 52510u:possessBurstAtTheSeamsDrakkari(p,hull,players);return 0; // 4.1629
        case 37851u:{ // 4.1762 the Arcano-Scorp's Tag: the aimed (else the nearest) living Greater Felfire Diemetradon 21462 within 30 yd
            // of the scorp without the Tag aura (its two cast conditions); the creature hears it (its SmartAI SPELLHIT rows: the
            // threat wipe and the Tag aura on itself), then TRIGGER_SPELL 37907's KILL_CREDIT2 21924 for the master.
            LocalRealmNpc* best=nullptr;float bestD=30.f*30.f;
            for(auto& m:npcs)if(m.entry==21462u&&!m.dead&&m.health&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==hull.mapId&&
                                m.instanceId==hull.instanceId&&!npcAuraCount(m,37851u)) {
                const float d=distance2(hull.x,hull.y,hull.z,m.x,m.y,m.z);
                if(d>30.f*30.f)continue;
                if(m.guid==target){best=&m;break;}
                if(d<=bestD){bestD=d;best=&m;}
            }
            if(!best)return 1;
            const uint64_t tagged=best->guid;
            smartFireEvents(*best,kLocalSmartEventSpellHit,p.guid,players,37851u,1);
            if(auto* heard=npc(tagged);heard&&!heard->dead)creatureAISpellHit(*heard,p.guid,37851u,players);
            npcKillCredit(p,21924u);
            LOG_INFO("[LOCAL_POSSESS] tag player=",p.guid," npc=",tagged);
            return 0;}
        case 38055u:{ // 4.1971 Destroy Deathforged Infernal (spell_q10612_10613_the_fel_and_the_furious): the infernals within 30 yd
            // of the reaver (GetGameObjectListWithEntryInGrid 184979, 30 yd; at most 10 of the list), each spawned one deactivated
            // (SetLootState GO_JUST_DEACTIVATED: back after its 120 s) with a KilledMonsterCredit 21959 for the charmer.
            // NOT KEPT: the Rocket Launcher 38083 at a trigger on each one (a visual); the grid list's order (the nearest ten here).
            if(hull.mapId!=530u||hull.instanceId)return 1;
            std::vector<std::pair<float,uint32_t>> near;
            for(uint32_t i=0;i<std::size(kLocalDeathforgedInfernalSpots);++i) {
                const auto& s=kLocalDeathforgedInfernalSpots[i];
                const float d=distance2(hull.x,hull.y,hull.z,s.x,s.y,s.z);
                if(d<=30.f*30.f)near.push_back({d,i});
            }
            std::sort(near.begin(),near.end());
            if(near.size()>10)near.resize(10);
            std::erase_if(possessTakenInfernals,[&](const auto& t){return t.second<=now;});
            uint32_t hit=0;
            for(const auto& [d,i]:near) {
                if(std::any_of(possessTakenInfernals.begin(),possessTakenInfernals.end(),[&](const auto& t){return t.first==i;}))continue;
                possessTakenInfernals.push_back({i,now+120.0});
                npcKillCredit(p,21959u);++hit;
            }
            LOG_INFO("[LOCAL_POSSESS] deathforged infernals player=",p.guid," reaver=",hull.guid," hit=",hit);
            return 0;}
        case 29992u:{ // 4.1760 Fill Moonwell Water: the focus within its radius of the robot
            if(!nearest(std::begin(kLocalThalanaarMoonwellSpots),std::end(kLocalThalanaarMoonwellSpots),5.f))return 1;
            possessCreateForMaster(p,23670u);return 0;}
        case 44422u:{ // 4.1760 Scavenge: the nearest egg not taken within 5 yd of the falcon
            const PossessCreditSpot* best=nullptr;uint32_t bestIndex=0;float bestD=5.f*5.f;
            for(uint32_t i=0;i<std::size(kLocalFjordHawkEggSpots);++i) {
                const auto& s=kLocalFjordHawkEggSpots[i];
                if(s.mapId!=hull.mapId||hull.instanceId)continue;
                bool taken=false;for(const auto& t:possessTakenEggs)if(t.first==i&&t.second>now)taken=true;
                const float d=distance2(hull.x,hull.y,hull.z,s.x,s.y,s.z);
                if(!taken&&d<=bestD){bestD=d;best=&s;bestIndex=i;}
            }
            if(!best)return 1;
            std::erase_if(possessTakenEggs,[&](const auto& t){return t.first==bestIndex||t.second<=now;});
            possessTakenEggs.push_back({bestIndex,now+300.0});
            possessCreateForMaster(p,34123u);return 0;}
        case 52245u:{ // 4.1992 Harvest Blight Crystal (Blight Geist 28750's SmartAI, It Rolls Downhill 12673)
            // SPELLHIT 52245: STORE_TARGET_LIST of the crystals within 25 yd, MOVE_TO_POS of the stored one (point 1); point 1
            // reached runs list 2875000 - face it, emotes 25 / 35 (2 s each), SET_LOOT_STATE 3 of the crystal, after 1 s
            // START_PATH 2875000 (one node: 6174.28, -2017.25, 245.116); the path's end casts Kill Credit - Blighted Geist
            // 52248 (KILL_CREDIT2 28740 at TARGET_UNIT_MASTER, the charmer) and despawns the geist after 2 s.
            // NOT KEPT: the walks (the geist stands at the crystal at once; the credit waits the walk from the crystal to the
            // path's node at its speed_walk 2.4), the emotes and the teleport visual 61456; the possession ends at the harvest
            // (the reference keeps the 60 s charm while the geist walks on its own).
            if(hull.mapId!=571u||hull.instanceId)return 1;
            std::erase_if(possessTakenBlightCrystals,[&](const auto& t){return t.second<=now;});
            const PossessCreditSpot* best=nullptr;uint32_t bestIndex=0;float bestD=25.f*25.f;
            for(uint32_t i=0;i<std::size(kLocalBlightCrystalSpots);++i) {
                const auto& s=kLocalBlightCrystalSpots[i];
                if(std::any_of(possessTakenBlightCrystals.begin(),possessTakenBlightCrystals.end(),[&](const auto& t){return t.first==i;}))continue;
                const float d=distance2(hull.x,hull.y,hull.z,s.x,s.y,s.z);
                if(d<=bestD){bestD=d;best=&s;bestIndex=i;}
            }
            if(!best)return 1;
            possessTakenBlightCrystals.push_back({bestIndex,now+300.0});
            constexpr float kPathX=6174.28f,kPathY=-2017.25f,kPathZ=245.116f,kWalk=2.4f*2.5f; // speed_walk x the base walk 2.5 yd/s
            const float walk=std::sqrt(distance2(best->x,best->y,best->z,kPathX,kPathY,kPathZ));
            const uint32_t creditMs=5000u+uint32_t(walk/kWalk*1000.f);
            hull.x=best->x;hull.y=best->y;hull.z=best->z;
            const uint64_t geist=hull.guid;
            possessEndRequest(p.guid);
            pendingDelayedCredits.push_back({p.guid,28740u,creditMs});
            if(auto* m=npc(geist);m&&!m->dead){m->npcDespawnPending=true;m->npcDespawnDelayMs=creditMs+2000u;m->npcDespawnRespawnSeconds=0;}
            LOG_INFO("[LOCAL_POSSESS] blight crystal player=",p.guid," geist=",geist," crystal=",bestIndex," creditMs=",creditMs);
            return 0;}
        case 39221u:{ // 4.1993 Artillery on the Warp-Gate (the Death's Door Fel Cannon 22443's bar, Fire At Will! 10911)
            // A DUMMY at TARGET_UNIT_NEARBY_ENTRY (the target bunny 22495, SpellRange 37: 50 yd); the bunny's SpellHit
            // (zone_blades_edge_mountains.cpp:89-127): the first hit keeps the caster's charmer and the cannon, from the third
            // a fire object, past the sixth RewardPlayerAndGroupAtEvent of the South Gate credit 22504 (a South Warp-Gate 22472
            // within 200 yd) else the North 22503, the Explosion bunny's cast, the cannon's DespawnOrUnsummon(5 s), the count
            // reset. UpdateAI resets the count once the kept cannon is no longer charmed (here: at the next hit).
            // NOT KEPT: the fire objects and the explosion (visuals), and the Fel Imps 22474 / Hounds 22500 UpdateAI summons
            // every 3 s from the first hit (SummonCreature without a position: WorldObject::SummonCreature's close point at the
            // bunny, Object.cpp:2385-2389; 10 s out of combat) to attack the cannon - a deviation, the fight is easier here.
            if(hull.mapId!=530u||hull.instanceId)return 1;
            int best=-1;float bestD=50.f*50.f;
            for(int i=0;i<int(std::size(kLocalFelCannonTargets));++i) {
                const auto& t=kLocalFelCannonTargets[i];
                const float d=distance2(hull.x,hull.y,hull.z,t.x,t.y,t.z);
                if(d<=bestD){bestD=d;best=i;}
            }
            if(best<0)return 1;
            auto& c=felCannonCounts[best];
            if(c.count){const auto* kept=npc(c.cannon);if(!kept||kept->dead||!kept->npcPossessedBy)c={};}
            if(++c.count==1){c.player=p.guid;c.cannon=hull.guid;}
            LOG_INFO("[LOCAL_POSSESS] fel cannon player=",p.guid," cannon=",hull.guid," target=",best," count=",c.count);
            if(c.count>6) {
                // Player::RewardPlayerAndGroupAtEvent: the living party members within 74 yd too.
                const auto group=partyOf(p.guid);const uint32_t credit=kLocalFelCannonTargets[best].credit;
                for(auto* m:players)if(m&&(m==&p||(group&&partyOf(m->guid)==group&&!m->dead&&m->mapId==p.mapId&&m->instanceId==p.instanceId&&
                    distance2(m->x,m->y,m->z,p.x,p.y,p.z)<=74.f*74.f)))npcKillCredit(*m,credit);
                if(auto* cannon=npc(c.cannon);cannon&&!cannon->dead){cannon->npcDespawnPending=true;cannon->npcDespawnDelayMs=5000u;cannon->npcDespawnRespawnSeconds=0;}
                c={};
            }
            return 0;}
        case kLocalTonkCannon:{ // 4.1814 the Steam Tonks in the 7 degree cone within 20 yd (TARGET_CHECK_ENTRY: friend or foe)
            constexpr float kCone=7.f*3.14159265358979323846f/180.f;
            std::vector<uint64_t> hit;
            for(const auto& m:npcs)if(m.entry==kLocalSteamTonk&&m.guid!=hull.guid&&!m.dead&&m.health&&!m.npcDespawned&&!m.npcUnsummoned&&
                                      m.mapId==hull.mapId&&m.instanceId==hull.instanceId&&distance2(hull.x,hull.y,hull.z,m.x,m.y,m.z)<=20.f*20.f&&
                                      localHasInArc(hull.x,hull.y,hull.orientation,m.x,m.y,kCone))hit.push_back(m.guid);
            const uint64_t from=hull.guid;
            for(const auto id:hit) {
                auto* victim=npc(id);auto* source=npc(from);
                if(!victim||!source||source->dead)break;
                damageNpcByVehicle(*victim,*source,p,18u+meleeRoll(4u),kLocalTonkCannon,kLocalVehiclePhysicalSchool,players);
            }
            LOG_INFO("[LOCAL_POSSESS] tonk cannon player=",p.guid," hits=",hit.size());
            return 0;}
        case kLocalTonkDropMine:{ // 4.1814 the Tonk Mine at the tonk (TARGET_DEST_CASTER), a timed summon of its own faction
            auto* mine=npcSummon(hull,kLocalTonkMine,hull.x,hull.y,hull.z,hull.orientation,kLocalSummonTimed,kLocalTonkMineDurationMs,
                                 kLocalTonkDropMine,false,players);
            if(!mine)return 1;
            if(tonkMines.size()<256)tonkMines.push_back({mine->guid,p.guid,kLocalTonkMineFuseMs});
            return 0;}
        case kLocalRacerRocketSlam:racerRocketSlam(p,hull);return 0; // P15
        case 54135u:case 54132u:{ // P15 Betrayal 12713: the Blightblood Troll's Powerful Strike (SCHOOL_DAMAGE 15300-20700 at the target
            // enemy, 5 s) and Concussion Blow (5000 and a 5 s stun, 25 s cooldown) at Overlord Drakuru 28998 (npc_overlord_drakuru_betrayal).
            // GERATEN: the target is the aimed creature or else the nearest Drakuru within 8 yd of the troll (the reference's
            // unit target is the possessed troll's own selection); the stun is not applied (the Lich King's epilogue is health based).
            LocalRealmNpc* victim=nullptr;float bestD=8.f*8.f;
            if(target)if(auto* aimed=npc(target);aimed&&!aimed->dead&&aimed->health&&aimed->entry==28998u)victim=aimed;
            if(!victim)for(auto& m:npcs)if(m.entry==28998u&&!m.dead&&m.health&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==hull.mapId&&m.instanceId==hull.instanceId) {
                const float d=distance2(hull.x,hull.y,hull.z,m.x,m.y,m.z);if(d<=bestD){bestD=d;victim=&m;}
            }
            if(!victim)return 1;
            const uint32_t amount=spellId==54135u?15300u+meleeRoll(5400u):5000u;
            damageNpcByVehicle(*victim,hull,p,amount,spellId,kLocalVehiclePhysicalSchool,players);
            return 0;}
        case 16054u:{ // P15 Seal of Ascension 4743: Emberstrife's Flames of the Black Flight - ACTIVATE_OBJECT at the Unforged Seal of
            // Ascension 175321 (its SmartGameObjectAI SPELLHIT despawns it) and SUMMON_OBJECT_WILD of the Forged Seal chest 175322 (300 s)
            // at the seal's place; the spell's 30 yd reach (SpellRange 4, TARGET_GAMEOBJECT_NEARBY_ENTRY of the seal).
            const LocalTransientObject* seal=nullptr;float bestD=30.f*30.f;
            for(const auto& o:transientObjects)if(o.entry==175321u&&o.mapId==hull.mapId&&o.instanceId==hull.instanceId) {
                const float d=distance2(hull.x,hull.y,hull.z,o.x,o.y,o.z);if(d<=bestD){bestD=d;seal=&o;}
            }
            if(!seal)return 1;
            const uint64_t sealGuid=seal->guid;const float sx=seal->x,sy=seal->y,sz=seal->z,so=seal->orientation;
            despawnObjects([&](const LocalTransientObject& o){return o.guid==sealGuid;},players);
            summonObject(hull,175322u,sx,sy,sz,so,300000u,false,0,spellId,players);
            LOG_INFO("[LOCAL_POSSESS] forged seal player=",p.guid," at=",sx,",",sy,",",sz);
            return 0;}
        case 37727u:case 39658u:{ // P15 Teron Gorefiend, I am... 10639 / 10645: the possessed Teron's Touch of Darkness (HEALTH_LEECH 4375 shadow
            // at the target enemy) and Death and Decay (a 18 s... PERSISTENT_AREA_AURA of 1313 at the target). GERATEN: both hit the aimed
            // creature (else the nearest Karsius 21877 within 30 yd) once - the leech's heal and the ground aura's ticks are not kept.
            LocalRealmNpc* victim=nullptr;float bestD=30.f*30.f;
            if(target)if(auto* aimed=npc(target);aimed&&!aimed->dead&&aimed->health&&aimed->guid!=hull.guid)victim=aimed;
            if(!victim)for(auto& m:npcs)if(m.entry==21877u&&!m.dead&&m.health&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==hull.mapId&&m.instanceId==hull.instanceId) {
                const float d=distance2(hull.x,hull.y,hull.z,m.x,m.y,m.z);if(d<=bestD){bestD=d;victim=&m;}
            }
            if(!victim)return 1;
            damageNpcByVehicle(*victim,hull,p,spellId==37727u?4375u:1313u,spellId,32,players);
            return 0;}
        case 37729u:case 37728u:return 0; // P15 Unholy Armor (+1080 armor) and Haste (+300 % melee haste): GERATEN - not kept (the possessor's own fight)
        case 54136u:return 0; // P15 Blightblood Infusion: PERIODIC_HEAL 925 and MOD_SCALE 15 at the master - GERATEN: not reproduced (the charmer is out of the fight)
        case kLocalTonkNitrousBoost: // 4.1814 MOD_INCREASE_SPEED 50 on the tonk: a recast refreshes the one aura
            for(auto& e:possessions)if(e.npc==hull.guid)e.nitrousBoost=true;
            return 0;
        default:break;
    }
    (void)target;
    return 2;
}
/// Burst at the Seams (59576) of the Reanimated Abomination, with its SmartAI SPELLHIT_TARGET rows: each Icy Ghoul,
/// Vicious Geist and Risen Alliance Soldier the knock-back reaches (15 yd) gives its kill-credit trigger (31743 /
/// 32168 / 32167) to the abomination's master; the first hit also bursts the abomination (its Explode casts and the
/// 50000 damage of 59580 on itself). Nothing in reach: nothing happens. The knock-back itself is not kept.
bool possessBurstAtTheSeams(LocalRealmPlayer& p,LocalRealmNpc& hull,const std::vector<LocalRealmPlayer*>& players) {
    static constexpr std::array<std::array<uint32_t,2>,3> credits{{{31142u,31743u},{31147u,32168u},{31205u,32167u}}};
    uint32_t hits=0;
    for(const auto& m:npcs)if(!m.dead&&m.health&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==hull.mapId&&m.instanceId==hull.instanceId&&
        distance2(hull.x,hull.y,hull.z,m.x,m.y,m.z)<=15.f*15.f)
        for(const auto& c:credits)if(m.entry==c[0]){npcKillCredit(p,c[1]);++hits;}
    if(!hits)return false;
    const uint64_t hullGuid=hull.guid;
    possessEndRequest(p.guid);
    if(auto* self=npc(hullGuid);self&&!self->dead)npcKillSelf(*self,players);
    LOG_INFO("[LOCAL_POSSESS] burst player=",p.guid," hits=",hits);
    return true;
}
/// 4.1629 Burst at the Seams (52510) of the Bloated Abomination (spell_q12690_burst_at_the_seams, Spells/spell_quest.cpp): each
/// Drakkari Skullcrusher (28844, its implicit-target condition) the knock-back reaches (18 yd) - with Burst at the Seams (12690)
/// incomplete for the charmer - explodes (its own Explode casts and 20000 + 50000 damage on itself; its SmartAI's Troll
/// Explosion / Suicide), the charmer casts Drakkari Skullcrusher Credit (52590: KILL_CREDIT2 29099 at itself) and, at every
/// 20th count, Summon Drakkari Chieftain (52616: the Drakkari Chieftain 28873 at a random point within 35 yd and KILL_CREDIT2
/// 28873 at itself); EFFECT_0's script despawns the abomination 2 s later, hit or not. Deviations: the knock-back itself, the
/// explosion visuals and the chieftain's TempSummon kind (a plain timed summon of 5 min here) are not kept.
void possessBurstAtTheSeamsDrakkari(LocalRealmPlayer& p,LocalRealmNpc& hull,const std::vector<LocalRealmPlayer*>& players) {
    std::vector<uint64_t> hit;
    if(localQuestIncomplete(p,12690u))for(const auto& m:npcs)if(m.entry==28844u&&!m.dead&&m.health&&!m.npcDespawned&&!m.npcUnsummoned&&
        m.mapId==hull.mapId&&m.instanceId==hull.instanceId&&distance2(hull.x,hull.y,hull.z,m.x,m.y,m.z)<=18.f*18.f)hit.push_back(m.guid);
    for(const auto guid:hit) {
        if(auto* m=npc(guid);m&&!m->dead)npcKillSelf(*m,players);
        npcKillCredit(p,29099u);
        uint32_t count=0; // Player::GetReqKillOrCastCurrentCount(12690, 29099)
        if(const auto* def=content->quest(12690u))for(const auto& q:p.quests)if(q.id==12690u)
            for(size_t k=0;k<def->objectives.size()&&k<q.progress.size();++k)
                if(def->objectives[k].type==LocalQuestObjective::Type::Kill&&def->objectives[k].entry==29099u)count=q.progress[k];
        if(count&&count%20==0) {
            float x=p.x,y=p.y,z=p.z;npcRandomPoint(p.mapId,p.x,p.y,p.z,35.f,x,y,z);
            npcSummonAt(p.mapId,p.instanceId,p.guid,28873u,x,y,z,p.orientation,kLocalSummonTimed,300000u,52616u,players);
            npcKillCredit(p,28873u);
        }
    }
    const uint64_t hullGuid=hull.guid;
    creatureTimedEvent(hullGuid,2000,[](Impl& gg,LocalRealmNpc& m,const std::vector<LocalRealmPlayer*>& pl){if(!m.npcDespawned)gg.npcForceDespawn(m,pl);});
    LOG_INFO("[LOCAL_POSSESS] burst drakkari player=",p.guid," hits=",hit.size());
}
