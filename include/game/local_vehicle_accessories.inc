// Vehicle::InstallAllAccessories: the creatures a vehicle creature
// carries (vehicle_template_accessory), included in LocalGameplay::Impl.
struct LocalVehicleAccessory { uint32_t vehicle,accessory; uint8_t seat; bool minion; uint8_t summonType; uint32_t timerMs; float x,y,z; };
static constexpr LocalVehicleAccessory kLocalVehicleAccessories[]={
#include "game/local_vehicle_accessories_generated.inc"
};
struct VehicleRider { uint64_t vehicle=0,rider=0; uint8_t seat=0; bool minion=false; float x=0,y=0,z=0; };
std::vector<VehicleRider> vehicleRiders;
// The vehicles whose accessories were installed since they last entered the world.
std::unordered_set<uint64_t> vehicleAccessoriesInstalled,vehicleEngaged;
static std::pair<const LocalVehicleAccessory*,const LocalVehicleAccessory*> vehicleAccessoriesOf(uint32_t entry) {
    const auto* first=std::begin(kLocalVehicleAccessories);const auto* last=std::end(kLocalVehicleAccessories);
    const auto lo=std::lower_bound(first,last,entry,[](const LocalVehicleAccessory& a,uint32_t e){return a.vehicle<e;});
    const auto hi=std::upper_bound(lo,last,entry,[](uint32_t e,const LocalVehicleAccessory& a){return e<a.vehicle;});
    return {lo,hi};
}
bool vehicleRiderOf(uint64_t guid) const {
    return std::any_of(vehicleRiders.begin(),vehicleRiders.end(),[&](const VehicleRider& r){return r.rider==guid;});
}
/// Before the creatures act: Vehicle::Reset -> InstallAllAccessories when a vehicle
/// is in the world without them (on spawn and respawn), and the minions again on evade.
bool installVehicleAccessories(const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false;
    // A vehicle that left the region enters the world again with new accessories.
    std::erase_if(vehicleAccessoriesInstalled,[&](uint64_t guid){return !npc(guid);});
    std::erase_if(vehicleEngaged,[&](uint64_t guid){return !npc(guid);});
    const size_t count=npcs.size();
    for(size_t i=0;i<count;++i) {
        auto& n=npcs[i];
        const auto [lo,hi]=vehicleAccessoriesOf(n.entry);
        if(lo==hi)continue;
        if(n.dead||n.npcDespawned||n.npcUnsummoned||!n.health){vehicleAccessoriesInstalled.erase(n.guid);continue;}
        const bool first=!vehicleAccessoriesInstalled.count(n.guid);
        // CreatureAI::EnterEvadeMode -> Vehicle::Reset(true): the engagement just ended.
        const bool engaged=n.targetGuid||std::any_of(n.threat.begin(),n.threat.end(),[](const auto& e){return e.guid!=0;});
        const bool evading=!first&&!engaged&&vehicleEngaged.count(n.guid);
        if(engaged)vehicleEngaged.insert(n.guid);else vehicleEngaged.erase(n.guid);
        if(!first&&!evading)continue;
        bool complete=true; // a seat the budget refused is filled on a later update
        for(const auto* a=lo;a!=hi;++a) {
            if(!first&&!a->minion)continue; // only install minions on evade mode
            const bool seated=std::any_of(vehicleRiders.begin(),vehicleRiders.end(),[&](const VehicleRider& r){
                if(r.vehicle!=n.guid||r.seat!=a->seat)return false;const auto* m=npc(r.rider);return m&&!m->dead;});
            if(seated)continue;
            // The realm's summon budget is shared with the scripts: accessories leave a quarter of it free.
            if(!content->npc(a->accessory))continue;
            if(npcLiveSummons()+kLocalMaxNpcSummons/4>=kLocalMaxNpcSummons||npcs.size()+8>=LocalGameplay::MaxNpcs){complete=false;continue;}
            const uint64_t vehicleGuid=n.guid;
            auto* made=npcSummon(n,a->accessory,n.x,n.y,n.z,n.orientation,a->summonType,a->timerMs,0,false,players);
            auto* vehicle=npc(vehicleGuid);
            if(!made||!vehicle){complete=false;continue;}
            std::erase_if(vehicleRiders,[&](const VehicleRider& r){return r.vehicle==vehicleGuid&&r.seat==a->seat;});
            vehicleRiders.push_back({vehicleGuid,made->guid,a->seat,a->minion,a->x,a->y,a->z});
            LOG_INFO("[LOCAL_VEHICLE] accessory vehicle=",vehicleGuid," entry=",a->accessory," guid=",made->guid," seat=",unsigned(a->seat)," minion=",a->minion?1:0);
            changed=true;
        }
        if(auto* vehicle=npc(n.guid);vehicle&&complete)vehicleAccessoriesInstalled.insert(vehicle->guid);
    }
    return changed;
}
/// After the creatures acted: a passenger rides at its seat's attachment point;
/// Unit::_ExitVehicle - a minion accessory dies with its vehicle and is unsummoned
/// when the vehicle leaves the world, any other passenger stays where it was.
bool updateVehicleRiders(const std::vector<LocalRealmPlayer*>& players) {
    if(vehicleRiders.empty())return false;
    bool changed=false;
    std::vector<VehicleRider> exits;
    std::erase_if(vehicleRiders,[&](const VehicleRider& r){
        auto* rider=npc(r.rider);
        if(!rider||rider->dead||rider->npcUnsummoned||rider->npcDespawned)return true;
        const auto* vehicle=npc(r.vehicle);
        if(!vehicle||vehicle->dead||vehicle->npcDespawned||vehicle->npcUnsummoned||vehicle->mapId!=rider->mapId||vehicle->instanceId!=rider->instanceId) {
            exits.push_back(r);return true;
        }
        const float c=std::cos(vehicle->orientation),s=std::sin(vehicle->orientation);
        const float x=vehicle->x+c*r.x-s*r.y,y=vehicle->y+s*r.x+c*r.y,z=vehicle->z+r.z;
        if(rider->x!=x||rider->y!=y||rider->z!=z||rider->orientation!=vehicle->orientation)changed=true;
        rider->x=x;rider->y=y;rider->z=z;rider->orientation=vehicle->orientation;
        rider->homeX=x;rider->homeY=y;rider->homeZ=z;
        return false;
    });
    for(const auto& r:exits) {
        auto* rider=npc(r.rider);if(!rider)continue;
        const auto* vehicle=npc(r.vehicle);
        if(r.minion) {
            if(vehicle&&vehicle->dead)npcKillSelf(*rider,players); // "Vehicle just died, we die too"
            else if(rider->npcSummonType)npcUnsummon(*rider,players); // UnSummon(2s), approximated as at once
        } else if(vehicle&&vehicle->dead) {
            rider->z=vehicle->z;rider->homeZ=vehicle->z; // the passenger leaves the seat at the vehicle's position
        } else if(rider->npcSummonType)npcUnsummon(*rider,players); // the vehicle left the region: its passengers go with it
        
        LOG_INFO("[LOCAL_VEHICLE] accessory exit vehicle=",r.vehicle," rider=",r.rider," minion=",r.minion?1:0);
        changed=true;
    }
    return changed;
}
