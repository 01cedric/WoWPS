#pragma once
// instance content (tools/local_realm/patch_instance_catalog.py).
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <tuple>
#include <utility>

namespace wowee::game {

/// ObjectMgr::LoadInstanceEncounters: a DungeonEncounter.dbc row an
/// instance_encounters row credits - by a creature kill (creditType 0) or a
/// spell cast (1). Sorted by (map, difficulty, creditType, creditEntry, id).
struct LocalInstanceEncounter { uint32_t id, mapId, difficulty, bit, creditType, creditEntry; };
inline constexpr LocalInstanceEncounter kLocalInstanceEncounters[] = {
#include "game/local_instance_encounters_generated.inc"
    {UINT32_MAX,UINT32_MAX,0u,0u,0u,0u}
};
inline constexpr uint32_t kLocalEncounterCreditKill = 0, kLocalEncounterCreditSpell = 1;

/// Map::UpdateEncounterState: the encounter a credit completes on a map at a
/// difficulty, or nullptr.
inline const LocalInstanceEncounter* localInstanceEncounter(uint32_t mapId,uint32_t difficulty,uint32_t creditType,uint32_t creditEntry) {
    const auto key=std::make_tuple(mapId,difficulty,creditType,creditEntry);
    const auto* end=std::end(kLocalInstanceEncounters)-1;
    const auto* it=std::lower_bound(std::begin(kLocalInstanceEncounters),end,key,[](const auto& e,const auto& k){
        return std::make_tuple(e.mapId,e.difficulty,e.creditType,e.creditEntry)<k;});
    return it!=end && std::make_tuple(it->mapId,it->difficulty,it->creditType,it->creditEntry)==key ? it : nullptr;
}

/// 3.75 ObjectMgr::LoadInstanceEncounters sets CREATURE_FLAG_EXTRA_DUNGEON_BOSS
/// on every creature an encounter credits by its kill (Creature::IsDungeonBoss).
inline bool localNpcDungeonBoss(uint32_t entry) {
    const auto* end=std::end(kLocalInstanceEncounters)-1;
    return std::any_of(std::begin(kLocalInstanceEncounters),end,[&](const auto& e){return e.creditType==kLocalEncounterCreditKill&&e.creditEntry==entry;});
}

/// creature.spawntimesecs of a catalog spawn on an instance map (15 s to
/// 7 days): the respawn Map::SaveCreatureRespawnTime keeps with the instance.
struct LocalInstanceRespawn { uint32_t guid, seconds; };
inline constexpr LocalInstanceRespawn kLocalInstanceRespawns[] = {
#include "game/local_instance_respawns_generated.inc"
    {UINT32_MAX,0u}
};
/// Zero when the spawn has no instance respawn time.
inline uint32_t localInstanceRespawnSeconds(uint32_t spawnId) {
    const auto* end=std::end(kLocalInstanceRespawns)-1;
    const auto* it=std::lower_bound(std::begin(kLocalInstanceRespawns),end,spawnId,[](const auto& r,uint32_t k){return r.guid<k;});
    return it!=end && it->guid==spawnId ? it->seconds : 0;
}

/// 2.98 InstanceScript boss states (tools/local_realm/patch_instance_scripts.py
/// from the pinned C++ instance scripts). EncounterState values.
inline constexpr uint8_t kLocalBossNotStarted = 0, kLocalBossInProgress = 1, kLocalBossFail = 2, kLocalBossDone = 3, kLocalBossSpecial = 4;
inline constexpr uint32_t kLocalMaxInstanceBosses = 64;
/// SetBossNumber of an instance script, by map.
struct LocalInstanceBossCount { uint32_t mapId, count; };
inline constexpr LocalInstanceBossCount kLocalInstanceBossCounts[] = {
#include "game/local_instance_boss_counts_generated.inc"
    {UINT32_MAX,0u}
};
inline uint32_t localInstanceBossCount(uint32_t mapId) {
    const auto* end=std::end(kLocalInstanceBossCounts)-1;
    const auto* it=std::lower_bound(std::begin(kLocalInstanceBossCounts),end,mapId,[](const auto& r,uint32_t k){return r.mapId<k;});
    return it!=end && it->mapId==mapId ? it->count : 0;
}
/// A creature whose BossAI(creature, bossId) drives a boss state, with the
/// transitions its script keeps: engage -> IN_PROGRESS, death -> DONE, evade
/// or reset -> NOT_STARTED (unless DONE). Sorted by (map, entry).
inline constexpr uint32_t kLocalBossFlagEngage = 1, kLocalBossFlagDeath = 2, kLocalBossFlagEvade = 4;
/// 3.02 BossAI::JustSummoned kept by the script: summons.Summon (despawned by
/// _Reset / _JustDied) and DoZoneInCombat(summon) while engaged.
inline constexpr uint32_t kLocalBossFlagSummonTrack = 8, kLocalBossFlagSummonZone = 16;
struct LocalInstanceBoss { uint32_t mapId, entry, bossId, flags; };
inline constexpr LocalInstanceBoss kLocalInstanceBosses[] = {
#include "game/local_instance_bosses_generated.inc"
    {UINT32_MAX,UINT32_MAX,0u,0u}
};
inline const LocalInstanceBoss* localInstanceBoss(uint32_t mapId,uint32_t entry) {
    const auto key=std::make_tuple(mapId,entry);
    const auto* end=std::end(kLocalInstanceBosses)-1;
    const auto* it=std::lower_bound(std::begin(kLocalInstanceBosses),end,key,[](const auto& r,const auto& k){return std::make_tuple(r.mapId,r.entry)<k;});
    return it!=end && std::make_tuple(it->mapId,it->entry)==key ? it : nullptr;
}
/// LoadDoorData rows: {map, door entry, boss id, type}; InstanceScript::
/// UpdateDoorState opens a door only when every rule on it agrees.
inline constexpr uint32_t kLocalDoorRoom = 0, kLocalDoorPassage = 1, kLocalDoorSpawnHole = 2;
struct LocalInstanceDoorRule { uint32_t mapId, doorEntry, bossId, type; };
inline constexpr LocalInstanceDoorRule kLocalInstanceDoorRules[] = {
#include "game/local_instance_doors_generated.inc"
    {UINT32_MAX,UINT32_MAX,0u,0u}
};
inline std::pair<const LocalInstanceDoorRule*,const LocalInstanceDoorRule*> localInstanceDoorRules(uint32_t mapId,uint32_t doorEntry) {
    const auto key=std::make_tuple(mapId,doorEntry);
    const auto* end=std::end(kLocalInstanceDoorRules)-1;
    const auto less=[](const auto& r,const auto& k){return std::make_tuple(r.mapId,r.doorEntry)<k;};
    const auto* first=std::lower_bound(std::begin(kLocalInstanceDoorRules),end,key,less);
    const auto* last=first;
    while(last!=end && std::make_tuple(last->mapId,last->doorEntry)==key)++last;
    return {first,last};
}
/// UpdateDoorState: ROOM open unless its boss is IN_PROGRESS, PASSAGE open
/// once DONE, SPAWN_HOLE open while IN_PROGRESS; `state(bossId)` answers.
template<class State> inline bool localInstanceDoorOpen(std::pair<const LocalInstanceDoorRule*,const LocalInstanceDoorRule*> rules,State state) {
    bool open=true;
    for(const auto* r=rules.first;r!=rules.second&&open;++r) {
        const uint8_t s=state(r->bossId);
        if(r->type==kLocalDoorRoom)open=s!=kLocalBossInProgress;
        else if(r->type==kLocalDoorPassage)open=s==kLocalBossDone;
        else if(r->type==kLocalDoorSpawnHole)open=s==kLocalBossInProgress;
    }
    return open;
}

/// 3.00 MapDifficulty.dbc (normal difficulty) of the instance maps: the
/// global reset period (InstanceSaveMgr::LoadResetTimes: whole days, at least
/// one; 0 never), the player cap (0 none) and Map.dbc's raid flag.
struct LocalInstanceMapRule { uint32_t mapId, resetDays, maxPlayers, raid; };
inline constexpr LocalInstanceMapRule kLocalInstanceMapRules[] = {
#include "game/local_instance_map_rules_generated.inc"
    {UINT32_MAX,0u,0u,0u}
};
inline const LocalInstanceMapRule* localInstanceMapRule(uint32_t mapId) {
    const auto* end=std::end(kLocalInstanceMapRules)-1;
    const auto* it=std::lower_bound(std::begin(kLocalInstanceMapRules),end,mapId,[](const auto& r,uint32_t k){return r.mapId<k;});
    return it!=end && it->mapId==mapId ? it : nullptr;
}
/// 4.1644 the name of a saved instance's difficulty in a lockout list. A raid's
/// Difficulty is its size and mode (RAID_DIFFICULTY_10MAN_NORMAL 0, 25MAN_NORMAL
/// 1, 10MAN_HEROIC 2, 25MAN_HEROIC 3), a dungeon's 0 normal and 1 heroic, so one
/// table for both named a 25-man normal raid "Heroic" and a 10-man heroic
/// "25-Man". Map.dbc's raid flag decides; an unknown map reads as a dungeon.
/// Null for a value that is not a difficulty of that kind of map.
inline const char* lockoutDifficultyName(uint32_t mapId, uint32_t difficulty) {
    static constexpr const char* kRaid[] = {"10 Player", "25 Player", "10 Player (Heroic)", "25 Player (Heroic)"};
    static constexpr const char* kDungeon[] = {"Normal", "Heroic"};
    const LocalInstanceMapRule* rule = localInstanceMapRule(mapId);
    if (rule && rule->raid) {
        // The table is the normal-difficulty row: a 3.3.5 raid with a 10/25
        // pair lists 10. A single-size raid (20/25/40) has difficulty 0 only.
        if (rule->maxPlayers == 10 || rule->maxPlayers == 0) return difficulty < 4 ? kRaid[difficulty] : nullptr;
        if (difficulty != 0) return nullptr;
        return rule->maxPlayers == 20 ? "20 Player" : rule->maxPlayers == 25 ? "25 Player"
             : rule->maxPlayers == 40 ? "40 Player" : "Normal";
    }
    return difficulty < 2 ? kDungeon[difficulty] : nullptr;
}
/// Config Instance.ResetTimeHour (default 4): the hour of the global resets.
inline constexpr uint32_t kLocalInstanceResetHour = 4;
/// SMSG_RAID_INSTANCE_MESSAGE warnings before a global reset
/// (InstanceSaveMgr::ResetTimeDelay): 1 h, 15 min, 5 min, 1 min.
inline constexpr uint32_t kLocalInstanceResetWarnings[] = {3600u, 900u, 300u, 60u};
/// The first global reset day after `day` for a period of `days`: the
/// periods count from day 0 (1970-01-01 at the reset hour).
inline uint32_t localInstanceNextResetDay(uint32_t day, uint32_t days) {
    return days ? (day / days + 1) * days : 0;
}
/// CREATURE_FLAG_EXTRA_INSTANCE_BIND creatures (sorted).
inline constexpr uint32_t kLocalInstanceBindCreatures[] = {
#include "game/local_instance_bind_creatures_generated.inc"
    UINT32_MAX
};
inline bool localInstanceBindCreature(uint32_t entry) {
    return std::binary_search(std::begin(kLocalInstanceBindCreatures),std::end(kLocalInstanceBindCreatures)-1,entry);
}
/// Config AccountInstancesPerHour (default 5): distinct non-raid instances a
/// player may enter within an hour (Player::CheckInstanceCount).
inline constexpr size_t kLocalMaxInstancesPerHour = 5;
inline constexpr uint32_t kLocalInstanceHourSeconds = 3600;

/// 3.01 InstanceScript::SetData / GetData types whose value GetData returns
/// unchanged: {map, type, persisted, IN_PROGRESS loads NOT_STARTED, initial,
/// counter, persistentOnly}. 3.22: a counter type's SetData adds one
/// whatever its data (`++M`: Scholomance's DATA_MINI_BOSSES). 3.26: a
/// persistent-only type is GetPersistentData's - the script's own code
/// stores it (StorePersistentData), a SetData leaves it alone (Shadow
/// Labyrinth's TYPE_RITUALISTS).
struct LocalInstanceDataType { uint32_t mapId, type, persisted, resetsInProgress, initial, counter, persistentOnly; };
inline constexpr LocalInstanceDataType kLocalInstanceDataTypes[] = {
#include "game/local_instance_data_generated.inc"
    {UINT32_MAX,UINT32_MAX,0u,0u,0u,0u,0u}
};
inline const LocalInstanceDataType* localInstanceDataType(uint32_t mapId,uint32_t type) {
    // The port owns this value: SetData(10) schedules an event; only Update
    // advances/stores the phase (pinned Sunken Temple WriteSaveDataMore).
    static constexpr LocalInstanceDataType statuePhase{109u,10u,1u,0u,0u,0u,1u};
    if(mapId==109u && type==10u)return &statuePhase;
    // the Mechanar's DATA_BRIDGE_MOB_DEATH_COUNT (mechanar.h DataIndex 0): Pathaleon's script stores it
    // (StorePersistentData, saved with the instance), not the instance script the generated table reads.
    static constexpr LocalInstanceDataType mechanarBridgeMobs{554u,0u,1u,0u,0u,0u,1u};
    if(mapId==554u && type==0u)return &mechanarBridgeMobs;
    // P14 f7 Serpentshrine Cavern's DATA_ALIVE_KEEPERS (serpent_shrine.h 22): GetData returns _aliveKeepersCount, which only the
    // keepers' SetData(20 respawned / 21 died) move (smartSetInstanceData) - a memory counter, not saved (no WriteSaveDataMore).
    static constexpr LocalInstanceDataType serpentshrineAliveKeepers{548u,22u,0u,0u,0u,0u,1u};
    if(mapId==548u && type==22u)return &serpentshrineAliveKeepers;
    const auto key=std::make_tuple(mapId,type);
    const auto* end=std::end(kLocalInstanceDataTypes)-1;
    const auto* it=std::lower_bound(std::begin(kLocalInstanceDataTypes),end,key,[](const auto& r,const auto& k){return std::make_tuple(r.mapId,r.type)<k;});
    return it!=end && std::make_tuple(it->mapId,it->type)==key ? it : nullptr;
}
/// P16 the range of a value the P16 instance ports save (restoreInstances): the classic scripts' _encounters and Razorfen Downs'
/// _gongPhase hold an EncounterState their SetData callers write (NOT_STARTED .. TO_BE_DECIDED 5); the Shattered Halls'
/// RescueTimer counts down from 100 min (Initialize) and is never set above it. (AzerothCore's readers take any number; the
/// realm refuses a value no script of the pin can write.)
inline bool localInstanceSavedValueInRange(uint32_t mapId,uint32_t type,uint32_t value) {
    switch(mapId) {
        case 33u:case 48u:case 70u:case 129u:return value<=5u;
        case 540u:return type!=1000u||value<=6000000u;
        // Trial of the Champion's m_auiEncounter[0..2] (EncounterState) and InstanceProgress (INSTANCE_PROGRESS_INITIAL ..
        // INSTANCE_PROGRESS_FINISHED 9); Load reads them as uint16.
        case 650u:return type==1003u?value<=9u:value<=5u;
        case 649u:return type!=1000u||value<=10u; // Trial of the Crusader's InstanceProgress (.. INSTANCE_PROGRESS_DONE 10)
        default:return true;
    }
}
/// Ported maps, including fields whose SetData/GetData have custom
/// side effects and are intentionally not in the pass-through save table.
inline bool localInstancePortDataType(uint32_t mapId,uint32_t type) {
    return localInstanceDataType(mapId,type)!=nullptr;
}
inline constexpr size_t kLocalMaxInstanceDataValues = 64;
/// 3.04 LoadMinionData: a boss's minions by creature entry, per map
/// (InstanceScript::AddMinion / UpdateMinionState); {map, entry, boss}.
struct LocalInstanceMinion { uint32_t mapId, entry, bossId; };
inline constexpr LocalInstanceMinion kLocalInstanceMinions[] = {
#include "game/local_instance_minions_generated.inc"
    {UINT32_MAX,UINT32_MAX,0u}
};
inline const LocalInstanceMinion* localInstanceMinion(uint32_t mapId,uint32_t entry) {
    const auto key=std::make_tuple(mapId,entry);
    const auto* end=std::end(kLocalInstanceMinions)-1;
    const auto* it=std::lower_bound(std::begin(kLocalInstanceMinions),end,key,[](const auto& r,const auto& k){return std::make_tuple(r.mapId,r.entry)<k;});
    return it!=end && std::make_tuple(it->mapId,it->entry)==key ? it : nullptr;
}
/// P16 LoadBossBoundaries (BossBoundaryData): the shapes a boss must stay inside - BossAI's SetBoundary(GetBossBoundary(bossId)),
/// CreatureAI::IsInBoundary / IsInBounds (every shape holds; AreaBoundary::IsWithinBoundary flips an inverted one). {map, boss,
/// kind, inverted, p0..p5}; kinds as AreaBoundary.h: 1 RectangleBoundary(minX, maxX, minY, maxY), 2 CircleBoundary(cx, cy, r),
/// 3 EllipseBoundary(cx, cy, rx, ry), 4 TriangleBoundary(a, b, c), 5 ParallelogramBoundary(a, b, d), 6 ZRangeBoundary(minZ, maxZ),
/// 7 CircleBoundary(center, point on the circle).
struct LocalInstanceBoundary { uint32_t mapId, bossId, kind, inverted; float p[6]; };
inline constexpr LocalInstanceBoundary kLocalInstanceBoundaries[] = {
#include "game/local_instance_boundaries_generated.inc"
    {UINT32_MAX,UINT32_MAX,0u,0u,{0,0,0,0,0,0}}
};
inline std::pair<const LocalInstanceBoundary*,const LocalInstanceBoundary*> localInstanceBoundaries(uint32_t mapId,uint32_t bossId) {
    const auto key=std::make_tuple(mapId,bossId);
    const auto* end=std::end(kLocalInstanceBoundaries)-1;
    const auto less=[](const auto& r,const auto& k){return std::make_tuple(r.mapId,r.bossId)<k;};
    const auto* lo=std::lower_bound(std::begin(kLocalInstanceBoundaries),end,key,less);
    const auto* hi=lo;while(hi!=end&&hi->mapId==mapId&&hi->bossId==bossId)++hi;
    return {lo,hi};
}
/// AreaBoundary::IsWithinBoundaryArea of one shape (double arithmetic as AreaBoundary.cpp).
inline bool localBoundaryArea(const LocalInstanceBoundary& b,double x,double y,double z) {
    const auto* p=b.p;
    // the half-plane sign of (pos - from) against the edge vector (ex, ey) (TriangleBoundary / ParallelogramBoundary)
    const auto side=[&](double fx,double fy,double ex,double ey){return ((x-fx)*ey-(y-fy)*ex)<0;};
    switch(b.kind) {
        case 1:return !(x<p[0]||x>p[1]||y<p[2]||y>p[3]);
        case 2:{const double ox=double(p[0])-x,oy=double(p[1])-y;return ox*ox+oy*oy<=double(p[2])*double(p[2]);}
        case 7:{const double rx=double(p[0])-p[2],ry=double(p[1])-p[3],ox=double(p[0])-x,oy=double(p[1])-y;return ox*ox+oy*oy<=rx*rx+ry*ry;}
        case 3:{const double ry2=double(p[3])*p[3],scale=ry2/(double(p[2])*p[2]),ox=double(p[0])-x,oy=double(p[1])-y;return ox*ox*scale+oy*oy<=ry2;}
        case 4:{ // a, b, c
            const double ax=p[0],ay=p[1],bx=p[2],by=p[3],cx=p[4],cy=p[5];
            const bool s1=side(bx,by,bx-ax,by-ay),s2=side(cx,cy,cx-bx,cy-by),s3=side(ax,ay,ax-cx,ay-cy);
            return s1==s2&&s2==s3;
        }
        case 5:{ // a, b, d; c = d + (b - a)
            const double ax=p[0],ay=p[1],bx=p[2],by=p[3],dx=p[4],dy=p[5],cx=dx+(bx-ax),cy=dy+(by-ay);
            const double abx=bx-ax,aby=by-ay,dax=ax-dx,day=ay-dy;
            const bool s1=((x-bx)*aby-(y-by)*abx)<0,s2=((x-ax)*day-(y-ay)*dax)<0;
            const bool s3=((y-dy)*abx-(x-dx)*aby)<0,s4=((y-cy)*dax-(x-cx)*day)<0;
            return s1==s2&&s2==s3&&s3==s4;
        }
        case 6:return p[0]<=z&&z<=p[1];
        default:return true;
    }
}
/// CreatureAI::IsInBoundary: true without a boundary.
inline bool localInstanceInBoundary(uint32_t mapId,uint32_t bossId,float x,float y,float z) {
    const auto [lo,hi]=localInstanceBoundaries(mapId,bossId);
    for(const auto* b=lo;b!=hi;++b)if(localBoundaryArea(*b,x,y,z)==(b->inverted!=0))return false;
    return true;
}
/// 3.16 LoadObjectData's creature entries: the object data index an instance
/// script stores one creature entry under (InstanceScript::AddObject /
/// GetCreature); {map, index, entry}. P16 an index several entries share has a
/// row per entry (sorted together): the first row is returned, the caller walks
/// the following ones of the same map and index (AddObject stores whichever of
/// them was created).
struct LocalInstanceStorage { uint32_t mapId, index, entry; };
inline constexpr LocalInstanceStorage kLocalInstanceStorage[] = {
#include "game/local_instance_storage_generated.inc"
    {UINT32_MAX,UINT32_MAX,0u}
};
inline const LocalInstanceStorage* localInstanceStorage(uint32_t mapId,uint32_t index) {
    const auto key=std::make_tuple(mapId,index);
    const auto* end=std::end(kLocalInstanceStorage)-1;
    const auto* it=std::lower_bound(std::begin(kLocalInstanceStorage),end,key,[](const auto& r,const auto& k){return std::make_tuple(r.mapId,r.index)<k;});
    return it!=end && std::make_tuple(it->mapId,it->index)==key ? it : nullptr;
}
/// 3.01 dungeon_access_template (difficulty 0) with MapDifficulty.dbc's
/// AreaTriggerText, and its dungeon_access_requirements (Player::Satisfy).
struct LocalInstanceAccess { uint32_t mapId, minLevel, maxLevel; const char* errorText; };
inline constexpr LocalInstanceAccess kLocalInstanceAccess[] = {
#include "game/local_instance_access_generated.inc"
    {UINT32_MAX,0u,0u,""}
};
inline const LocalInstanceAccess* localInstanceAccess(uint32_t mapId) {
    const auto* end=std::end(kLocalInstanceAccess)-1;
    const auto* it=std::lower_bound(std::begin(kLocalInstanceAccess),end,mapId,[](const auto& r,uint32_t k){return r.mapId<k;});
    return it!=end && it->mapId==mapId ? it : nullptr;
}
inline constexpr uint32_t kLocalAccessAchievement = 0, kLocalAccessQuest = 1, kLocalAccessItem = 2;
struct LocalInstanceAccessRequirement { uint32_t mapId, type, id, faction, leaderOnly; const char* note; };
inline constexpr LocalInstanceAccessRequirement kLocalInstanceAccessRequirements[] = {
#include "game/local_instance_access_requirements_generated.inc"
    {UINT32_MAX,0u,0u,0u,0u,""}
};
inline std::pair<const LocalInstanceAccessRequirement*,const LocalInstanceAccessRequirement*> localInstanceAccessRequirements(uint32_t mapId) {
    const auto* end=std::end(kLocalInstanceAccessRequirements)-1;
    const auto less=[](const auto& r,uint32_t k){return r.mapId<k;};
    const auto* first=std::lower_bound(std::begin(kLocalInstanceAccessRequirements),end,mapId,less);
    const auto* last=first;while(last!=end&&last->mapId==mapId)++last;
    return {first,last};
}

} // namespace wowee::game
