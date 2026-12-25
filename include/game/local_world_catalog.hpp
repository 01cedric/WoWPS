#pragma once
#include "game/local_gameplay.hpp"
#include <memory>
#include <string>
#include <vector>

namespace wowee::game {
struct LocalCatalogStart {
    uint8_t race = 1, classId = 1, level = 1;
    uint32_t mapId = 0;
    float x = 0, y = 0, z = 0, orientation = 0;
};
// Destination metadata only: upstream teleport SQL does not contain the
// triggering area geometry (that lives in the user's client DBCs).
struct LocalCatalogDestination {
    uint32_t id = 0, mapId = 0;
    std::string name;
    float x = 0, y = 0, z = 0, orientation = 0;
    bool instanceMap = false;
};
struct LocalCatalogMap {
    uint32_t id = 0, spawnCount = 0;
    bool instanceMap = false;
    std::string upstreamScript;
};
struct LocalCatalogIoStats {
    uint64_t diskReads = 0, cacheHits = 0;
    size_t cacheBytes = 0;
};
class LocalWorldCatalog {
public:
    static constexpr float CellSize = 256, MaxRadius = 256;
    // 2.96: 64 KiB - an encounter boss's record carries its loot references.
    static constexpr size_t MaxResults = 128, MaxRecordBytes = 65536;
    LocalWorldCatalog();
    ~LocalWorldCatalog();
    LocalWorldCatalog(const LocalWorldCatalog&) = delete;
    LocalWorldCatalog& operator=(const LocalWorldCatalog&) = delete;
    bool load(const std::string& directory, std::string& error);
    bool query(uint32_t mapId, float x, float y, float radius, size_t limit,
               std::vector<LocalNpcSpawn>& result, std::string& error) const;
    bool query3D(uint32_t mapId, float x, float y, float z, float radius, size_t limit,
                 std::vector<LocalNpcSpawn>& result, std::string& error) const;
    bool npc(uint32_t id, LocalNpcDefinition& result, std::string& error) const;
    bool item(uint32_t id, LocalItemDefinition& result, std::string& error) const;
    bool quest(uint32_t id, LocalQuestDefinition& result, std::string& error) const;
    bool questsForNpc(uint32_t id, std::vector<LocalQuestDefinition>& result, std::string& error) const;
    bool questsForObject(uint32_t entry, std::vector<LocalQuestDefinition>& result, std::string& error) const;
    // 2.39: the spawn's default movement (false when it idles or the catalog
    // carries no motion table) and a waypoint_data path (at most 1024 nodes).
    bool spawnMotion(uint32_t guid, LocalSpawnMotion& result) const;
    bool waypointPath(uint32_t pathId, std::vector<LocalWaypointNode>& result, std::string& error) const;
    bool hasMotion() const;
    // 2.40: the gossip packs (patch_gossip_catalog.py): a creature entry's
    // menu id and npcflag, a menu with its texts and options, an npc_text.
    bool gossipOwner(uint32_t entry, LocalGossipOwner& result) const;
    // GameObject GOOBER gossip menus (gameobject_template.data3), stored in
    // their own keyed-by-entry pack so creature npcflags remain disjoint.
    bool gameObjectGossipOwner(uint32_t entry, LocalGossipOwner& result) const;
    bool gossipMenu(uint32_t menuId, LocalGossipMenu& result, std::string& error) const;
    bool gossipText(uint32_t textId, LocalGossipText& result, std::string& error) const;
    bool hasGossip() const;
    // 2.41: the summoned object templates (patch_object_catalog.py's
    // objects.pack): type, display, size, flags, name and data0..23.
    bool object(uint32_t entry, LocalObjectTemplate& result, std::string& error) const;
    bool hasObjects() const;
    // 2.71: the placed quest chests (patch_quest_catalog.py's qobjects.idx /
    // qobjects.pack): the ids within `radius` (2D) on a map, nearest first,
    // and one object as a LocalGameObject (kind Chest, catalogObject set).
    bool questObjectsNear(uint32_t mapId, float x, float y, float radius, size_t limit, std::vector<uint32_t>& result) const;
    bool questObject(uint32_t id, LocalGameObject& result, std::string& error) const;
    bool hasQuestObjects() const;
    // 2.97: the instance maps' objects (iobjects.pack, ids with bit 29).
    bool instanceObjectsNear(uint32_t mapId, float x, float y, float radius, size_t limit, std::vector<uint32_t>& result) const;
    bool instanceObject(uint32_t id, LocalGameObject& result, std::string& error) const;
    // 2.98: every instance object id of a map (for the doors its boss states move).
    bool instanceObjectsOnMap(uint32_t mapId, std::vector<uint32_t>& result) const;
    // 2.73: the game_event a spawn belongs to (eventspawns.idx), 0 for none.
    uint32_t spawnEvent(uint32_t guid) const;
    // every game_event the spawn belongs to (a spawn of several events streams while any of them runs).
    // a value with bit 31 is a negative membership: the spawn leaves while that event (the low bits) runs.
    std::vector<uint32_t> spawnEvents(uint32_t guid) const;
    // 2.78: the spawn's creature.phasemask (phasespawns.idx; 1 when unlisted)
    // and the spell_area rows of the phase spells (phaseareas.idx).
    uint32_t spawnPhaseMask(uint32_t guid) const;
    struct PhaseArea { uint32_t spell=0,area=0,questStart=0,questStartStatus=0,questEnd=0,questEndStatus=0;int32_t auraSpell=0;
        uint32_t raceMask=0,phaseMask=0;uint8_t gender=2;bool autocast=false; };
    const std::vector<PhaseArea>& phaseAreas() const;
    // 2.82: the vehicle templates a character boards by spell click
    // (patch_vehicle_catalog.py's vehicles.idx): Vehicle.dbc id, the click
    // spell, the seats (count, driving seat, the ones a character may enter,
    // attachment offsets) and the click conditions on the clicker.
    struct VehicleBoarding { uint32_t entry=0,vehicleId=0,spell=0;uint8_t seats=0,controller=0,usable=0;uint32_t rideDurationMs=0; // 4.1224 the click spell's SpellDuration (0: until the rider leaves)
        bool passengersOnly=false; // 4.1225 no seat a character drives: the controller seat is the first usable one, not driven
        bool summonedOnly=false; // 4.1226 a spell's summon (SUMMON_CATEGORY_VEHICLE): boarded by the summoning cast alone

        std::array<std::array<float,3>,8> offsets{};std::vector<LocalGossipCondition> conditions; };
    const VehicleBoarding* vehicleBoarding(uint32_t entry) const;
    // 2.83: the vehicle action bars of the boardable vehicles (vehiclekits.idx),
    // keyed by Vehicle.dbc id like the authored kits.
    const std::vector<LocalVehicleKit>& vehicleKits() const;
    uint32_t fingerprint() const;
    const std::vector<LocalCatalogStart>& starts() const;
    const std::vector<LocalCatalogMap>& maps() const;
    const std::vector<LocalCatalogDestination>& destinations() const;
    // Useful for regression tests and diagnostics; no full-world allocation.
    size_t lastQueryRecordsRead() const;
    LocalCatalogIoStats ioStats() const;
private:
    bool questContacts(uint32_t key, std::vector<LocalQuestDefinition>& result, std::string& error) const;
    bool queryImpl(uint32_t mapId, float x, float y, float z, bool useHeight,
                   float radius, size_t limit, std::vector<LocalNpcSpawn>& result,
                   std::string& error) const;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
