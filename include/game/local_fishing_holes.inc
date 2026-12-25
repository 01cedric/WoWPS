// the fishing holes on the authority: PoolMgr's spawned members (a mother pool's max_limit child pools, each
// child pool's max_limit holes, an unpooled hole always), GameObject::Use FISHINGHOLE's opens until the urand(data2,
// data3) MaxOpens, the despawn, and PoolMgr::UpdatePool's respawn after spawntimesecs (a random member of the pool, or
// of the mother pool's child pools). A spawned hole stands as a wild transient object while a character is near it.
// Included inside LocalGameplay::Impl after local_npc_objects.inc.
struct FishingHoleRuntime { bool active=false; uint32_t opens=0,maxOpens=0,respawnMs=0; uint64_t objectGuid=0; };
std::vector<FishingHoleRuntime> fishingHoles;
uint32_t fishingHoleScanMs=0;
// The pools roll on their own engine so that spawning them leaves the combat rolls' sequence alone.
std::mt19937 fishingHoleRandom{0x46495348u};
uint32_t holeRoll(uint32_t maximum){return std::uniform_int_distribution<uint32_t>(0,maximum)(fishingHoleRandom);}
void spawnFishingHole(size_t i) {
    const auto& h=kLocalFishingHoles[i];auto& s=fishingHoles[i];
    s.active=true;s.opens=0;s.respawnMs=0;s.maxOpens=h.minOpens+holeRoll(h.maxOpens-h.minOpens); // urand(data2, data3); meleeRoll is inclusive
}
/// A hole spawned or waiting for its respawn holds its place in the pool.
bool fishingHoleHeld(size_t i) const { return fishingHoles[i].active||fishingHoles[i].respawnMs; }
/// PoolGroup::SpawnObject: up to `limit` of the members not yet spawned, at random.
void spawnFishingPoolMembers(uint32_t pool,uint32_t limit) {
    std::vector<size_t> idle;size_t held=0;
    for(size_t i=0;i<fishingHoles.size();++i) {
        if(kLocalFishingHoles[i].pool!=pool)continue;
        if(fishingHoleHeld(i))++held;else idle.push_back(i);
    }
    while(held<limit&&!idle.empty()){const size_t k=holeRoll(uint32_t(idle.size()-1));spawnFishingHole(idle[k]);idle.erase(idle.begin()+long(k));++held;}
}
/// The same one level up: a mother pool's max_limit child pools.
void spawnFishingMotherPool(uint32_t mother) {
    std::vector<uint32_t> idle;size_t held=0;
    for(const auto& p:kLocalFishingPools) {
        if(p.motherPool!=mother)continue;
        bool on=false;
        for(size_t i=0;i<fishingHoles.size()&&!on;++i)on=kLocalFishingHoles[i].pool==p.pool&&fishingHoleHeld(i);
        if(on)++held;else idle.push_back(p.pool);
    }
    const uint32_t limit=localFishingMotherLimit(mother);
    while(held<limit&&!idle.empty()) {
        const size_t k=holeRoll(uint32_t(idle.size()-1));const uint32_t pool=idle[k];idle.erase(idle.begin()+long(k));
        if(const auto* p=localFishingPool(pool))spawnFishingPoolMembers(pool,p->maxLimit);
        ++held;
    }
}
void initFishingHoles() {
    fishingHoles.assign(std::size(kLocalFishingHoles),{});
    for(size_t i=0;i<fishingHoles.size();++i)if(!kLocalFishingHoles[i].pool)spawnFishingHole(i);
    for(const auto& p:kLocalFishingPools)if(!p.motherPool)spawnFishingPoolMembers(p.pool,p.maxLimit);
    for(const auto& m:kLocalFishingMotherPools)spawnFishingMotherPool(m.pool);
}
/// 4.1342 a hole of a world event stands only while the event runs.
bool fishingHoleEventOn(size_t i) const {
    const uint32_t e=kLocalFishingHoles[i].event;
    return !e||std::binary_search(activeWorldEvents.begin(),activeWorldEvents.end(),e);
}
/// The spawned hole whose data0 radius holds the bobber, nearest within 20 yards; its index or SIZE_MAX.
size_t fishingHoleAround(uint32_t mapId,uint32_t instanceId,float x,float y,float z) {
    if(instanceId||fishingHoles.empty())return SIZE_MAX;
    size_t best=SIZE_MAX;float range=kLocalFishingHoleSearch*kLocalFishingHoleSearch;
    for(size_t i=0;i<fishingHoles.size();++i) {
        const auto& h=kLocalFishingHoles[i];
        if(!fishingHoles[i].active||h.mapId!=mapId||!fishingHoleEventOn(i))continue;
        const float d=distance2(x,y,z,h.x,h.y,h.z);
        if(d<=range&&d<=float(h.radius)*float(h.radius)){range=d;best=i;}
    }
    return best;
}
/// HandleLootReleaseOpcode of a FISHINGHOLE: AddUse; at MaxOpens GO_JUST_DEACTIVATED, the respawn timer from spawntimesecs.
void useFishingHole(size_t i,const std::vector<LocalRealmPlayer*>& players) {
    auto& s=fishingHoles[i];
    if(++s.opens<s.maxOpens)return;
    s.active=false;s.respawnMs=std::max<uint32_t>(1000,kLocalFishingHoles[i].respawnSecs*1000u);
    if(const uint64_t guid=s.objectGuid){s.objectGuid=0;despawnObjects([&](const LocalTransientObject& o){return o.guid==guid;},players);}
    LOG_INFO("[LOCAL_FISHING] hole spawn=",kLocalFishingHoles[i].spawn," depleted opens=",s.opens);
}
bool fishingHolesTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    if(fishingHoles.empty())initFishingHoles();
    bool changed=false;
    for(size_t i=0;i<fishingHoles.size();++i) {
        auto& s=fishingHoles[i];
        if(s.active||!s.respawnMs)continue;
        if(s.respawnMs>elapsedMs){s.respawnMs-=elapsedMs;continue;}
        s.respawnMs=0;
        const auto& h=kLocalFishingHoles[i];
        if(!h.pool){spawnFishingHole(i);continue;}
        const auto* pool=localFishingPool(h.pool);
        if(pool&&pool->motherPool) {
            // PoolMgr::UpdatePool -> SpawnPool<Pool>(mother, trigger): the child pool goes, a random one of the mother's comes.
            for(size_t k=0;k<fishingHoles.size();++k)if(kLocalFishingHoles[k].pool==h.pool){
                fishingHoles[k].active=false;fishingHoles[k].respawnMs=0;
                if(const uint64_t guid=fishingHoles[k].objectGuid){fishingHoles[k].objectGuid=0;despawnObjects([&](const LocalTransientObject& o){return o.guid==guid;},players);changed=true;}
            }
            spawnFishingMotherPool(pool->motherPool);
        } else spawnFishingPoolMembers(h.pool,pool?pool->maxLimit:1);
    }
    fishingHoleScanMs+=elapsedMs;
    if(fishingHoleScanMs<1000)return changed;
    fishingHoleScanMs=0;
    for(size_t i=0;i<fishingHoles.size();++i) {
        auto& s=fishingHoles[i];const auto& h=kLocalFishingHoles[i];
        if(s.objectGuid&&!transientObject(s.objectGuid))s.objectGuid=0; // the wild-object sweep took it
        if(s.objectGuid&&!fishingHoleEventOn(i)) { // 4.1342 its event ended (GameEventMgr::GameEventUnspawn)
            const uint64_t guid=s.objectGuid;s.objectGuid=0;despawnObjects([&](const LocalTransientObject& o){return o.guid==guid;},players);changed=true;
        }
        if(!s.active||s.objectGuid||!fishingHoleEventOn(i))continue;
        const bool near=std::any_of(players.begin(),players.end(),[&](const auto* p){
            return p&&!p->instanceId&&p->mapId==h.mapId&&distance2(p->x,p->y,p->z,h.x,h.y,h.z)<=kLocalFishingHoleShowRadius*kLocalFishingHoleShowRadius;});
        if(!near||transientObjects.size()+wsgReservedObjectViews()>=kLocalMaxTransientObjects)continue;
        LocalTransientObject obj;
        nextTransientObjectSerial=(nextTransientObjectSerial+1)&0x3fffffffu;if(!nextTransientObjectSerial)nextTransientObjectSerial=1;
        obj.guid=localTransientObjectGuid(nextTransientObjectSerial);
        const auto* t=objectTemplate(h.entry);
        obj.entry=h.entry;obj.displayId=h.displayId;obj.mapId=h.mapId;obj.instanceId=0;obj.type=kLocalObjectTypeFishingHole;
        obj.x=h.x;obj.y=h.y;obj.z=h.z;obj.orientation=h.orientation;obj.scale=t&&t->size>0.f?t->size:1.f;
        transientObjects.push_back(obj);++transientObjectsRevision;s.objectGuid=obj.guid;changed=true;
    }
    return changed;
}
// P15c 13833 Blood Is Thicker: the Pool of Blood (194479, a GAMEOBJECT_TYPE_FISHINGHOLE: data0 3 yd, loot 27003, data2/data3 3-4 opens)
// that Spawn Blood Pool 63471 (spell_spawn_blood_pool: TRANS_DOOR at the caster's X/Y at the liquid's level, SpellDuration 180 s)
// places where a character carrying Animal Blood 46221 enters water (spell_gen_animal_blood::OnRemove, the aura's interrupt flag 0x80
// "not above water": a removal other than expiry while IsInWater). A pool is a wild timed object; its opens are counted here.
static constexpr uint32_t kBloodPoolEntry=194479,kBloodPoolDisplay=8610,kBloodPoolLoot=27003,kBloodPoolMs=180000,kBloodPoolRadius=3;
std::unordered_map<uint64_t,uint32_t> bloodPoolOpens; // object guid -> catches left (urand(data2, data3))
void spawnBloodPool(const LocalRealmPlayer& p) {
    // spell_spawn_blood_pool::SetDest: the liquid's surface under the caster, else the caster's own height.
    float level=p.z;
    if(liquidSampler) {
        const auto liquid=liquidSampler(p.mapId,p.x,p.y,p.z,kLocalCollisionHeight);
        if(liquid.kind&&std::isfinite(liquid.level))level=liquid.level;
    }
    if(transientObjects.size()+wsgReservedObjectViews()>=kLocalMaxTransientObjects)return;
    LocalTransientObject obj;
    nextTransientObjectSerial=(nextTransientObjectSerial+1)&0x3fffffffu;if(!nextTransientObjectSerial)nextTransientObjectSerial=1;
    obj.guid=localTransientObjectGuid(nextTransientObjectSerial);
    const auto* t=objectTemplate(kBloodPoolEntry);
    obj.entry=kBloodPoolEntry;obj.displayId=t&&t->displayId?t->displayId:kBloodPoolDisplay;obj.mapId=p.mapId;obj.instanceId=p.instanceId;
    obj.type=kLocalObjectTypeFishingHole;obj.x=p.x;obj.y=p.y;obj.z=level;obj.orientation=p.orientation;obj.scale=t&&t->size>0.f?t->size:0.75f;
    obj.remainingMs=kBloodPoolMs;obj.timed=true;obj.spellId=63471;
    transientObjects.push_back(obj);++transientObjectsRevision;
    bloodPoolOpens[obj.guid]=3+holeRoll(1); // GameObject::Use FISHINGHOLE: urand(data2, data3) = urand(3, 4)
    LOG_INFO("[LOCAL_FISHING] blood pool player=",p.guid," guid=",obj.guid," at=",p.x,",",p.y,",",level);
}
/// The Pool of Blood whose data0 radius holds the bobber (LookupFishingHoleAround, nearest within 20 yd); its object guid or 0.
uint64_t bloodPoolAround(uint32_t mapId,uint32_t instanceId,float x,float y,float z) {
    uint64_t best=0;float range=kLocalFishingHoleSearch*kLocalFishingHoleSearch;
    for(auto it=bloodPoolOpens.begin();it!=bloodPoolOpens.end();) {
        const auto* o=transientObject(it->first);
        if(!o){it=bloodPoolOpens.erase(it);continue;} // timed out
        const float d=distance2(x,y,z,o->x,o->y,o->z);
        if(o->mapId==mapId&&o->instanceId==instanceId&&d<=range&&d<=float(kBloodPoolRadius)*float(kBloodPoolRadius)){range=d;best=it->first;}
        ++it;
    }
    return best;
}
/// AddUse of a Pool of Blood catch: at MaxOpens it is deactivated and goes.
void useBloodPool(uint64_t guid,const std::vector<LocalRealmPlayer*>& players) {
    const auto it=bloodPoolOpens.find(guid);
    if(it==bloodPoolOpens.end()||--it->second)return;
    bloodPoolOpens.erase(it);
    despawnObjects([&](const LocalTransientObject& o){return o.guid==guid;},players);
}
