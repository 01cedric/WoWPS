#include "game/local_banishment.hpp"
#include "game/local_world_catalog.hpp"
#include "game/local_creature_combat.hpp"
#include "game/local_holiday.hpp" // 4.1819 localBlastenheimerCannon
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <queue>
#include <stdexcept>
#include <tuple>

namespace wowee::game {
namespace {
using Json = nlohmann::json;
uint32_t u32(const unsigned char* p) { return uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24; }
uint64_t u64(const unsigned char* p) { return u32(p) | uint64_t(u32(p+4))<<32; }
int32_t i32(const unsigned char* p) { const uint32_t v=u32(p); int32_t result; std::memcpy(&result,&v,4);return result; }
float f32(const unsigned char* p) { const uint32_t v=u32(p);float result;std::memcpy(&result,&v,4);return result; }
uint32_t number(const Json& j,const char* key,uint32_t fallback=0,uint32_t maximum=1000000000) {
    if(!j.contains(key))return fallback;
    const auto& v=j.at(key);
    if(!v.is_number_integer() || v.get<int64_t>()<0 || v.get<uint64_t>()>maximum)throw std::runtime_error(std::string("Catalog number: ")+key);
    return v.get<uint32_t>();
}
int32_t signedNumber(const Json& j,const char* key,int32_t fallback=0,int32_t minimum=-42000,int32_t maximum=42999) {
    if(!j.contains(key))return fallback;
    const auto& v=j.at(key);if(!v.is_number_integer())throw std::runtime_error(std::string("Catalog signed number: ")+key);
    const auto value=v.get<int64_t>();if(value<minimum||value>maximum)throw std::runtime_error(std::string("Catalog signed number range: ")+key);
    return int32_t(value);
}
// A 64-bit unsigned field: creature_immunities.MechanicsMask is a bigint.
uint64_t wide(const Json& j,const char* key,uint64_t fallback=0) {
    if(!j.contains(key))return fallback;
    const auto& v=j.at(key);
    if(!v.is_number_integer() || (v.is_number_integer() && !v.is_number_unsigned() && v.get<int64_t>()<0))throw std::runtime_error(std::string("Catalog number: ")+key);
    return v.get<uint64_t>();
}
float real(const Json& j,const char* key,float fallback=0,float maximum=200000) {
    if(!j.contains(key))return fallback;
    if(!j.at(key).is_number())throw std::runtime_error(std::string("Catalog float: ")+key);
    const float v=j.at(key).get<float>();
    if(!std::isfinite(v)||std::abs(v)>maximum)throw std::runtime_error(std::string("Catalog coordinate: ")+key);
    return v;
}
std::string label(const Json& j,const char* key,size_t max,bool empty=false) {
    if(!j.contains(key)||!j.at(key).is_string())throw std::runtime_error(std::string("Catalog string: ")+key);
    auto v=j.at(key).get<std::string>();if((!empty&&v.empty())||v.size()>max||v.find('\0')!=std::string::npos)throw std::runtime_error(std::string("Catalog string length: ")+key);return v;
}
const Json& array(const Json& j,const char* key,size_t max) {
    const auto& v=j.at(key);if(!v.is_array()||v.size()>max)throw std::runtime_error(std::string("Catalog array: ")+key);return v;
}
struct File {
    static constexpr size_t PageBytes = 4096, Ways = 4;
    struct Page {
        uint64_t number = UINT64_MAX, age = 0;
        std::array<unsigned char, PageBytes> data{};
    };
    mutable std::ifstream stream;
    uint64_t bytes=0;
    std::string path;
    size_t cachePages = 16;
    mutable std::vector<Page> pages;
    mutable uint64_t clock = 0, diskReads = 0, cacheHits = 0;
    void open(const std::string& p) {
        path=p;stream.open(p,std::ios::binary);if(!stream)throw std::runtime_error("Cannot open catalog file: "+p);
        stream.seekg(0,std::ios::end);const auto end=stream.tellg();
        if(end<0||uint64_t(end)>512ULL*1024*1024)throw std::runtime_error("Invalid catalog file size: "+p);
        bytes=uint64_t(end);
    }
    void diskRead(uint64_t offset, void* output, size_t count) const {
        stream.clear();stream.seekg(std::streamoff(offset),std::ios::beg);
        stream.read(static_cast<char*>(output),std::streamsize(count));
        if(!stream)throw std::runtime_error("Catalog read failed: "+path);
        ++diskReads;
    }
    void read(uint64_t offset,void* output,size_t count) const {
        if(offset>bytes||count>bytes-offset)throw std::runtime_error("Truncated catalog file: "+path);
        if (!count) return;
        // Large one-off manifest reads must not evict the hot random-access
        // pages. Page data is bounded to 768 KiB per catalog, plus small metadata.
        if (count > 32768) { diskRead(offset, output, count); return; }
        if (pages.empty()) pages.resize(cachePages);
        auto* dst = static_cast<unsigned char*>(output);
        while (count) {
            const uint64_t pageNumber = offset / PageBytes;
            const size_t begin = size_t(pageNumber % (pages.size() / Ways)) * Ways;
            Page* hit = nullptr; Page* victim = &pages[begin];
            for (size_t i=begin; i<begin+Ways; ++i) {
                auto& page=pages[i];
                if (page.number == pageNumber) {hit=&page;break;}
                if (page.age < victim->age) victim=&page;
            }
            if (hit) ++cacheHits;
            else {
                hit=victim;
                const uint64_t pageOffset=pageNumber*PageBytes;
                // Publish the key only after a successful read.
                hit->number=UINT64_MAX;
                diskRead(pageOffset,hit->data.data(),size_t(std::min<uint64_t>(PageBytes,bytes-pageOffset)));
                hit->number=pageNumber;
            }
            hit->age=++clock;
            const size_t within=size_t(offset % PageBytes);
            const size_t take=std::min(count,PageBytes-within);
            std::memcpy(dst,hit->data.data()+within,take);
            dst+=take;offset+=take;count-=take;
        }
    }
};
struct Records : File {
    uint32_t count=0,width=0;
    void open(const std::string& path,uint32_t expectedWidth) {
        File::open(path);std::array<unsigned char,16> header{};read(0,header.data(),header.size());
        if(std::memcmp(header.data(),"WPCAT01\0",8))throw std::runtime_error("Catalog header/version: "+path);
        count=u32(header.data()+8);width=u32(header.data()+12);
        if(count>1000000||width!=expectedWidth||16+uint64_t(count)*width>bytes)throw std::runtime_error("Catalog index bounds: "+path);
    }
    bool get(uint32_t id,Json& result) const {
        uint32_t lo=0,hi=count;std::array<unsigned char,16> row{};
        while(lo<hi){const uint32_t mid=lo+(hi-lo)/2;read(16+uint64_t(mid)*16,row.data(),16);
            if(u32(row.data())<id)lo=mid+1;else hi=mid;}
        if(lo>=count)return false;
        read(16+uint64_t(lo)*16,row.data(),16);if(u32(row.data())!=id)return false;
        const uint64_t offset=u64(row.data()+4);const uint32_t size=u32(row.data()+12);
        if(offset<16+uint64_t(count)*16||!size||size>LocalWorldCatalog::MaxRecordBytes)throw std::runtime_error("Catalog record bounds: "+path);
        std::string text(size,'\0');read(offset,text.data(),size);result=Json::parse(text);return true;
    }
    /// 2.39: a raw record (the patrol paths), bounded by `maxBytes`.
    bool getBytes(uint32_t id,std::vector<unsigned char>& result,size_t maxBytes) const {
        uint32_t lo=0,hi=count;std::array<unsigned char,16> row{};
        while(lo<hi){const uint32_t mid=lo+(hi-lo)/2;read(16+uint64_t(mid)*16,row.data(),16);
            if(u32(row.data())<id)lo=mid+1;else hi=mid;}
        if(lo>=count)return false;
        read(16+uint64_t(lo)*16,row.data(),16);if(u32(row.data())!=id)return false;
        const uint64_t offset=u64(row.data()+4);const uint32_t size=u32(row.data()+12);
        if(offset<16+uint64_t(count)*16||!size||size>maxBytes)throw std::runtime_error("Catalog record bounds: "+path);
        result.resize(size);read(offset,result.data(),size);return true;
    }
};
LocalItemStack stack(const Json& j) {
    LocalItemStack s;s.itemId=number(j,"itemId",0,UINT32_MAX);s.count=uint16_t(number(j,"count",1,65535));
    if(!s.itemId||!s.count)throw std::runtime_error("Catalog zero item stack");
    return s;
}
}
struct LocalWorldCatalog::Impl {
    Records cells,npcs,items,quests,contacts;
    File spawns;
    // 2.39: optional motion table (16-byte rows by spawn guid) and the
    // patrol paths (raw 24-byte nodes per path id).
    File motion;Records paths;bool hasMotion=false;uint32_t motionCount=0;
    // 2.40: optional gossip packs (12-byte owner rows by entry, the menus, the texts).
    File gossipOwners,gossipGoOwners;Records gossipMenus,gossipTexts;bool hasGossip=false;uint32_t gossipOwnerCount=0,gossipGoOwnerCount=0;
    // 2.41: optional summoned object templates (patch_object_catalog.py).
    Records objects;bool hasObjects=false;
    // 2.71: the quest chests, their positions held in memory (20 bytes each).
    struct QuestObjectRow{uint32_t id,map;float x,y,z;};
    std::vector<QuestObjectRow> questObjectRows;Records questObjects;bool hasQuestObjects=false;
    Records sharedLoot;bool hasSharedLoot=false; // 4.1119 oloot.pack: the large chest tables, by loot id
    static constexpr size_t kSharedLootRecordBytes=262144;
    std::vector<QuestObjectRow> instanceObjectRows;Records instanceObjects;bool hasInstanceObjects=false; // 2.97
    // 2.73: (spawn guid, game_event id) of the holiday spawns, sorted.
    std::vector<std::pair<uint32_t,uint32_t>> eventSpawns;
    std::vector<std::pair<uint32_t,uint32_t>> phaseSpawns; // 2.78
    std::vector<LocalWorldCatalog::PhaseArea> phaseAreas; // 2.78
    std::vector<LocalWorldCatalog::VehicleBoarding> vehicles; // 2.82, by entry
    std::vector<LocalVehicleKit> vehicleKits; // 2.83, by Vehicle.dbc id
    uint32_t fingerprint=0;
    bool loaded=false;
    std::vector<LocalCatalogStart> starts;
    std::vector<LocalCatalogMap> maps;
    std::vector<LocalCatalogDestination> destinations;
    mutable size_t lastRead=0;
    bool cell(uint32_t map,int32_t x,int32_t y,uint64_t& offset,uint32_t& count) const {
        const auto wanted=std::make_tuple(map,x,y);uint32_t lo=0,hi=cells.count;
        std::array<unsigned char,24> row{};
        while(lo<hi){uint32_t mid=lo+(hi-lo)/2;cells.read(16+uint64_t(mid)*24,row.data(),24);
            const auto key=std::make_tuple(u32(row.data()),i32(row.data()+4),i32(row.data()+8));
            if(key<wanted)lo=mid+1;else hi=mid;}
        if(lo>=cells.count)return false;
        cells.read(16+uint64_t(lo)*24,row.data(),24);
        if(std::make_tuple(u32(row.data()),i32(row.data()+4),i32(row.data()+8))!=wanted)return false;
        offset=u64(row.data()+12);count=u32(row.data()+20);
        // A malformed cell can never cause unbounded work or heap allocation.
        if(count>65536||offset%28||offset>spawns.bytes||uint64_t(count)*28>spawns.bytes-offset)throw std::runtime_error("Catalog cell range");
        return true;
    }
};
LocalWorldCatalog::LocalWorldCatalog():impl_(std::make_unique<Impl>()){}
LocalWorldCatalog::~LocalWorldCatalog()=default;
bool LocalWorldCatalog::load(const std::string& directory,std::string& error) {
    error.clear();
    try {
        auto next=std::make_unique<Impl>();File manifest;manifest.open(directory+"/manifest.json");
        if(!manifest.bytes||manifest.bytes>2*1024*1024)throw std::runtime_error("Catalog manifest size");
        std::string text(size_t(manifest.bytes),'\0');manifest.read(0,text.data(),text.size());const auto j=Json::parse(text);
        if(number(j,"schemaVersion")!=1||number(j,"cellSize")!=256)throw std::runtime_error("Catalog manifest version");
        next->fingerprint=number(j,"fingerprint",0,UINT32_MAX);if(!next->fingerprint)throw std::runtime_error("Catalog fingerprint missing");
        next->cells.cachePages=64;next->spawns.cachePages=64;
        next->cells.open(directory+"/cells.idx",24);next->spawns.open(directory+"/spawns.pack");
        if(next->spawns.bytes%28)throw std::runtime_error("Catalog spawn alignment");
        next->npcs.open(directory+"/npcs.pack",16);next->items.open(directory+"/items.pack",16);
        next->quests.open(directory+"/quests.pack",16);next->contacts.open(directory+"/contacts.pack",16);
        std::vector<const File*> files{static_cast<File*>(&next->cells),&next->spawns,static_cast<File*>(&next->npcs),static_cast<File*>(&next->items),static_cast<File*>(&next->quests),static_cast<File*>(&next->contacts)};
        // 2.39: the motion table and the patrol paths travel together; a
        // catalog compiled without them (before patch_motion_catalog.py) has
        // creatures that stand still.
        if(j.at("files").contains("motion.pack")&&j.at("files").contains("paths.pack")) {
            next->motion.cachePages=32;next->paths.cachePages=32;
            next->motion.open(directory+"/motion.pack");
            std::array<unsigned char,16> header{};next->motion.read(0,header.data(),header.size());
            if(std::memcmp(header.data(),"WPMOT01\0",8)||u32(header.data()+12)!=16)throw std::runtime_error("Catalog motion header");
            next->motionCount=u32(header.data()+8);
            if(next->motionCount>1000000||16+uint64_t(next->motionCount)*16!=next->motion.bytes)throw std::runtime_error("Catalog motion bounds");
            next->paths.open(directory+"/paths.pack",16);
            next->hasMotion=true;
            files.push_back(&next->motion);files.push_back(static_cast<File*>(&next->paths));
        }
        // 2.40: the gossip packs travel together (patch_gossip_catalog.py).
        if(j.at("files").contains("gossip.pack")&&j.at("files").contains("gossip_texts.pack")&&j.at("files").contains("gossip_owners.pack")) {
            next->gossipOwners.cachePages=16;next->gossipMenus.cachePages=32;next->gossipTexts.cachePages=32;
            next->gossipOwners.open(directory+"/gossip_owners.pack");
            std::array<unsigned char,16> header{};next->gossipOwners.read(0,header.data(),header.size());
            if(std::memcmp(header.data(),"WPGOW01\0",8)||u32(header.data()+12)!=12)throw std::runtime_error("Catalog gossip owners header");
            next->gossipOwnerCount=u32(header.data()+8);
            if(next->gossipOwnerCount>1000000||16+uint64_t(next->gossipOwnerCount)*12!=next->gossipOwners.bytes)throw std::runtime_error("Catalog gossip owners bounds");
            next->gossipMenus.open(directory+"/gossip.pack",16);next->gossipTexts.open(directory+"/gossip_texts.pack",16);
            next->hasGossip=true;
            files.push_back(&next->gossipOwners);files.push_back(static_cast<File*>(&next->gossipMenus));files.push_back(static_cast<File*>(&next->gossipTexts));
        }
        // GameObject GOOBER gossip owners are distinct from creature gossip
        // owners: the same numeric entry can exist in both tables.
        if(j.at("files").contains("gossip_go_owners.pack")) {
            next->gossipGoOwners.cachePages=8;next->gossipGoOwners.open(directory+"/gossip_go_owners.pack");
            std::array<unsigned char,16> header{};next->gossipGoOwners.read(0,header.data(),header.size());
            if(std::memcmp(header.data(),"WPGOG01\0",8)||u32(header.data()+12)!=8)throw std::runtime_error("Catalog GO gossip owners header");
            next->gossipGoOwnerCount=u32(header.data()+8);
            if(next->gossipGoOwnerCount>1000000||16+uint64_t(next->gossipGoOwnerCount)*8!=next->gossipGoOwners.bytes)
                throw std::runtime_error("Catalog GO gossip owners bounds");
            files.push_back(&next->gossipGoOwners);
        }
        // 2.41: the summoned object templates (patch_object_catalog.py).
        if(j.at("files").contains("objects.pack")) {
            next->objects.cachePages=16;next->objects.open(directory+"/objects.pack",16);
            next->hasObjects=true;files.push_back(static_cast<File*>(&next->objects));
        }
        // 2.71: the quest chests (patch_quest_catalog.py).
        if(j.at("files").contains("qobjects.pack")&&j.at("files").contains("qobjects.idx")) {
            File index;index.open(directory+"/qobjects.idx");
            std::array<unsigned char,16> header{};index.read(0,header.data(),header.size());
            const uint32_t count=u32(header.data()+8);
            if(std::memcmp(header.data(),"WPQOBJ1\0",8)||u32(header.data()+12)!=20||count>200000||16+uint64_t(count)*20!=index.bytes)
                throw std::runtime_error("Catalog quest object index");
            std::vector<unsigned char> rows(size_t(count)*20);index.read(16,rows.data(),rows.size());
            next->questObjectRows.reserve(count);
            for(uint32_t i=0;i<count;++i) {
                const auto* r=rows.data()+size_t(i)*20;Impl::QuestObjectRow row{u32(r),u32(r+4),0,0,0};
                std::memcpy(&row.x,r+8,4);std::memcpy(&row.y,r+12,4);std::memcpy(&row.z,r+16,4);
                if(!(row.id&0x40000000u)||!std::isfinite(row.x)||!std::isfinite(row.y)||!std::isfinite(row.z))throw std::runtime_error("Catalog quest object row");
                next->questObjectRows.push_back(row);
            }
            std::sort(next->questObjectRows.begin(),next->questObjectRows.end(),[](const auto& a,const auto& b){return std::tie(a.map,a.id)<std::tie(b.map,b.id);});
            if(j.at("files").at("qobjects.idx").at("bytes").get<uint64_t>()!=index.bytes)throw std::runtime_error("Catalog file size differs from manifest: qobjects.idx");
            next->questObjects.cachePages=16;next->questObjects.open(directory+"/qobjects.pack",16);
            next->hasQuestObjects=true;files.push_back(static_cast<File*>(&next->questObjects));
        }
        // the chest tables above a record's rows (patch_quest_catalog.py).
        if(j.at("files").contains("oloot.pack")) {
            next->sharedLoot.cachePages=4;next->sharedLoot.open(directory+"/oloot.pack",16);
            next->hasSharedLoot=true;files.push_back(static_cast<File*>(&next->sharedLoot));
        }
        // 2.97: the instance maps' objects (patch_instance_catalog.py).
        if(j.at("files").contains("iobjects.pack")&&j.at("files").contains("iobjects.idx")) {
            File index;index.open(directory+"/iobjects.idx");
            std::array<unsigned char,16> header{};index.read(0,header.data(),header.size());
            const uint32_t count=u32(header.data()+8);
            if(std::memcmp(header.data(),"WPIOBJ1\0",8)||u32(header.data()+12)!=20||count>200000||16+uint64_t(count)*20!=index.bytes)
                throw std::runtime_error("Catalog instance object index");
            std::vector<unsigned char> rows(size_t(count)*20);index.read(16,rows.data(),rows.size());
            next->instanceObjectRows.reserve(count);
            for(uint32_t i=0;i<count;++i) {
                const auto* r=rows.data()+size_t(i)*20;Impl::QuestObjectRow row{u32(r),u32(r+4),0,0,0};
                std::memcpy(&row.x,r+8,4);std::memcpy(&row.y,r+12,4);std::memcpy(&row.z,r+16,4);
                if(!(row.id&kLocalInstanceObjectIdBit)||(row.id&0x40000000u)||!std::isfinite(row.x)||!std::isfinite(row.y)||!std::isfinite(row.z))
                    throw std::runtime_error("Catalog instance object row");
                next->instanceObjectRows.push_back(row);
            }
            std::sort(next->instanceObjectRows.begin(),next->instanceObjectRows.end(),[](const auto& a,const auto& b){return std::tie(a.map,a.id)<std::tie(b.map,b.id);});
            if(j.at("files").at("iobjects.idx").at("bytes").get<uint64_t>()!=index.bytes)throw std::runtime_error("Catalog file size differs from manifest: iobjects.idx");
            next->instanceObjects.cachePages=16;next->instanceObjects.open(directory+"/iobjects.pack",16);
            next->hasInstanceObjects=true;files.push_back(static_cast<File*>(&next->instanceObjects));
        }
        // 2.73: the holiday spawns' events (patch_event_spawn_catalog.py).
        if(j.at("files").contains("eventspawns.idx")) {
            File index;index.open(directory+"/eventspawns.idx");
            std::array<unsigned char,16> header{};index.read(0,header.data(),header.size());
            const uint32_t count=u32(header.data()+8);
            if(std::memcmp(header.data(),"WPEVSP1\0",8)||u32(header.data()+12)!=8||count>500000||16+uint64_t(count)*8!=index.bytes||
               j.at("files").at("eventspawns.idx").at("bytes").get<uint64_t>()!=index.bytes)throw std::runtime_error("Catalog event spawn index");
            std::vector<unsigned char> rows(size_t(count)*8);index.read(16,rows.data(),rows.size());
            for(uint32_t i=0;i<count;++i)next->eventSpawns.emplace_back(u32(rows.data()+size_t(i)*8),u32(rows.data()+size_t(i)*8+4));
            if(!std::is_sorted(next->eventSpawns.begin(),next->eventSpawns.end()))throw std::runtime_error("Catalog event spawn order");
        }
        // 2.78: the spawns' phase masks and the phase spell_area rows (patch_phase_catalog.py).
        if(j.at("files").contains("phasespawns.idx")) {
            File index;index.open(directory+"/phasespawns.idx");
            std::array<unsigned char,16> header{};index.read(0,header.data(),header.size());
            const uint32_t count=u32(header.data()+8);
            if(std::memcmp(header.data(),"WPPHSP1\0",8)||u32(header.data()+12)!=8||count>500000||16+uint64_t(count)*8!=index.bytes||
               j.at("files").at("phasespawns.idx").at("bytes").get<uint64_t>()!=index.bytes)throw std::runtime_error("Catalog phase spawn index");
            std::vector<unsigned char> rows(size_t(count)*8);index.read(16,rows.data(),rows.size());
            for(uint32_t i=0;i<count;++i) {
                const uint32_t mask=u32(rows.data()+size_t(i)*8+4);if(!mask)throw std::runtime_error("Catalog phase spawn mask");
                next->phaseSpawns.emplace_back(u32(rows.data()+size_t(i)*8),mask);
            }
            if(!std::is_sorted(next->phaseSpawns.begin(),next->phaseSpawns.end()))throw std::runtime_error("Catalog phase spawn order");
        }
        if(j.at("files").contains("phaseareas.idx")) {
            File index;index.open(directory+"/phaseareas.idx");
            std::array<unsigned char,16> header{};index.read(0,header.data(),header.size());
            const uint32_t count=u32(header.data()+8);
            if(std::memcmp(header.data(),"WPPHAR1\0",8)||u32(header.data()+12)!=40||count>10000||16+uint64_t(count)*40!=index.bytes||
               j.at("files").at("phaseareas.idx").at("bytes").get<uint64_t>()!=index.bytes)throw std::runtime_error("Catalog phase area index");
            std::vector<unsigned char> rows(size_t(count)*40);index.read(16,rows.data(),rows.size());
            for(uint32_t i=0;i<count;++i) {
                const auto* r=rows.data()+size_t(i)*40;PhaseArea a;
                a.spell=u32(r);a.area=u32(r+4);a.questStart=u32(r+8);a.questStartStatus=u32(r+12);a.questEnd=u32(r+16);a.questEndStatus=u32(r+20);
                a.auraSpell=int32_t(u32(r+24));a.raceMask=u32(r+28);a.phaseMask=u32(r+32);a.gender=r[36];a.autocast=r[37]!=0;
                if(!a.spell||!a.phaseMask||a.gender>2)throw std::runtime_error("Catalog phase area row");
                next->phaseAreas.push_back(a);
            }
        }
        // 2.82: the boardable vehicle templates (patch_vehicle_catalog.py).
        if(j.at("files").contains("vehicles.idx")) {
            File index;index.open(directory+"/vehicles.idx");
            std::array<unsigned char,16> header{};index.read(0,header.data(),header.size());
            const uint32_t count=u32(header.data()+8);constexpr uint32_t width=184; // 4.1224 WPVEHI2: the ride duration, 4.1225 WPVEHI3: the flags
            if(std::memcmp(header.data(),"WPVEHI3\0",8)||u32(header.data()+12)!=width||count>4096||16+uint64_t(count)*width!=index.bytes||
               j.at("files").at("vehicles.idx").at("bytes").get<uint64_t>()!=index.bytes)throw std::runtime_error("Catalog vehicle index");
            std::vector<unsigned char> rows(size_t(count)*width);index.read(16,rows.data(),rows.size());
            for(uint32_t i=0;i<count;++i) {
                const auto* r=rows.data()+size_t(i)*width;VehicleBoarding v;
                v.entry=u32(r);v.vehicleId=u32(r+4);v.spell=u32(r+8);v.seats=r[12];v.controller=r[13];v.usable=r[14];const uint8_t conditions=r[15];
                v.rideDurationMs=u32(r+176);if(v.rideDurationMs>3600000)throw std::runtime_error("Catalog vehicle ride duration");
                if(r[180]>3||r[181]||r[182]||r[183])throw std::runtime_error("Catalog vehicle flags");
                v.passengersOnly=(r[180]&1)!=0;v.summonedOnly=(r[180]&2)!=0; // 4.1226
                for(size_t seat=0;seat<8;++seat)for(size_t a=0;a<3;++a)v.offsets[seat][a]=f32(r+16+seat*12+a*4);
                if(!v.entry||!v.vehicleId||!v.spell||!v.seats||v.seats>8||v.controller>=v.seats||!(v.usable>>v.controller&1u)||
                   (v.usable>>v.seats)||conditions>4||(!v.passengersOnly&&v.offsets[v.controller]!=std::array<float,3>{})||
                   (!next->vehicles.empty()&&next->vehicles.back().entry>=v.entry))throw std::runtime_error("Catalog vehicle row");
                for(const auto& seat:v.offsets)for(const float c:seat)if(!std::isfinite(c)||std::abs(c)>20)throw std::runtime_error("Catalog vehicle seat");
                for(uint8_t k=0;k<conditions;++k) {
                    const auto* c=r+112+size_t(k)*16;LocalGossipCondition g;
                    g.type=c[0];g.elseGroup=c[1];g.negative=c[2]!=0;g.value1=u32(c+4);g.value2=u32(c+8);g.value3=u32(c+12);
                    if(c[2]>1||c[3])throw std::runtime_error("Catalog vehicle condition");
                    v.conditions.push_back(g);
                }
                next->vehicles.push_back(std::move(v));
            }
        }
        // 2.83: the vehicle action bars (patch_vehicle_catalog.py).
        if(j.at("files").contains("vehiclekits.idx")) {
            File index;index.open(directory+"/vehiclekits.idx");
            std::array<unsigned char,16> header{};index.read(0,header.data(),header.size());
            const uint32_t count=u32(header.data()+8);constexpr uint32_t width=360; // 4.1227 WPVKIT2: + hit and credit entries
            if(std::memcmp(header.data(),"WPVKIT2\0",8)||u32(header.data()+12)!=width||count>4096||16+uint64_t(count)*width!=index.bytes||
               j.at("files").at("vehiclekits.idx").at("bytes").get<uint64_t>()!=index.bytes)throw std::runtime_error("Catalog vehicle kit index");
            std::vector<unsigned char> rows(size_t(count)*width);index.read(16,rows.data(),rows.size());
            for(uint32_t i=0;i<count;++i) {
                const auto* r=rows.data()+size_t(i)*width;LocalVehicleKit kit;
                kit.id=u32(r);kit.maxPower=u32(r+4);kit.regenPerSecond=u32(r+8);kit.minPitch=f32(r+12);kit.maxPitch=f32(r+16);kit.muzzleHeight=f32(r+20);
                if(!kit.id||kit.maxPower<100||kit.maxPower>1000000||(kit.regenPerSecond&&kit.regenPerSecond<10)||kit.regenPerSecond>10000/* 4.1900 0: no regeneration (the Mutated Abomination) */||!(kit.minPitch>=-1.4f)||!(kit.maxPitch<=1.4f)||
                   !(kit.minPitch<=kit.maxPitch)||!(kit.muzzleHeight>=0&&kit.muzzleHeight<=20)||(!next->vehicleKits.empty()&&next->vehicleKits.back().id>=kit.id))
                    throw std::runtime_error("Catalog vehicle kit row");
                bool any=false;
                for(size_t slot=0;slot<kLocalVehicleAbilities;++slot) {
                    const auto* b=r+24+slot*56;auto& a=kit.abilities[slot];
                    a.spellId=u32(b);if(!a.spellId)continue;any=true;
                    a.powerCost=u32(b+4);a.cooldownMs=u32(b+8);a.damage=u32(b+12);a.seatMask=b[16];a.schoolMask=b[17];
                    a.powerType=b[18]==2?LocalVehiclePowerType::Mana:b[18]?LocalVehiclePowerType::Energy:LocalVehiclePowerType::None; // 4.1505 2: manaa.interruptOnMove=b[19]!=0;
                    a.range=f32(b+20);a.projectileSpeed=f32(b+24);a.projectileGravity=f32(b+28);a.projectileRadius=f32(b+32);
                    a.projectileLifetimeMs=u32(b+36);a.castTimeMs=u32(b+40);a.areaRadius=f32(b+44);
                    a.hitEntry=u32(b+48);a.creditEntry=u32(b+52); // 4.1227 a quest ability (damage 0, no projectile)
                    if(a.hitEntry&&a.hitEntry!=kLocalVehicleGroundImpactAbility&&(a.damage||a.projectileSpeed||a.areaRadius))throw std::runtime_error("Catalog vehicle quest ability");
                    if(a.hitEntry==kLocalVehicleGroundImpactAbility&&(!validLocalVehicleGroundTiming(a.creditEntry)||!a.damage||!(a.areaRadius>0)||a.castTimeMs))
                        throw std::runtime_error("Catalog vehicle ground impact ability"); // P14
                    if(a.creditEntry&&!a.hitEntry)throw std::runtime_error("Catalog vehicle quest credit");
                    if(a.hitEntry==kLocalVehicleNpcCastAbility&&(a.creditEntry>5||a.creditEntry==3))throw std::runtime_error("Catalog vehicle creature-cast ability"); // 4.1427, 4.1428 2: a possess port; P14 4: cast by the seat's vehicle, 5: at the targeted ally
                    if(a.hitEntry==kLocalVehicleDeliveryAbility&&!a.creditEntry)throw std::runtime_error("Catalog vehicle delivery ability"); // 4.1430
                    if(a.hitEntry==kLocalVehicleScriptedAbility&&(a.creditEntry<1||a.creditEntry>38))throw std::runtime_error("Catalog vehicle scripted ability"); // P14 32-38, P16 30-31 the gunship cannons, 4.1436, 4.1543 2-3, 4.1548 4, 4.1586 5-6, 4.1591 7, 4.1598 8, 4.1614 9, 4.1663 10-11, 4.1669 12, 4.1716 13, 4.1762 14, 4.1812 15, 4.1900 21, P14 22-28 (4.1797: the cap had stayed at 12, so the shipped catalog did not load)
                    if(a.hitEntry==kLocalVehicleDestinationAbility&&((a.creditEntry&~(kLocalVehicleDestinationJump|kLocalVehicleDestinationImpactMask))||
                       !a.creditEntry))throw std::runtime_error("Catalog vehicle destination ability"); // 4.1543 (P14 a cast time too)
                    // The authored kits' rules (loadContent), plus instant abilities alone.
                    if(b[18]>2||b[19]>1||!a.seatMask||a.cooldownMs<100||a.cooldownMs>600000/* 4.1614 ten minutes (was 60 s) */||(!a.damage&&!a.hitEntry&&a.spellId!=62552/* 4.1253 Defend */&&a.spellId!=66482/* 4.1533 ToC Defend */&&a.spellId!=64077/* 4.1356 Refresh Mount */&&a.spellId!=48363&&a.spellId!=48397/* 4.1255 the villager seat */&&a.spellId!=49550/* 4.1430 Call Out Injured Soldier */)||a.damage>1000000||!(a.range>0&&a.range<=60)||
                       !validLocalVehicleSchool(a.schoolMask)||!(a.areaRadius>=0&&a.areaRadius<=40)||a.castTimeMs>10000/* 4.1505 the vehicle cast */||a.powerCost>kit.maxPower||
                       (a.powerType==LocalVehiclePowerType::None&&a.powerCost)||
                       (a.projectileSpeed?(a.projectileSpeed<1||a.projectileSpeed>120||!(a.projectileGravity>=0&&a.projectileGravity<=30)||
                        !(a.projectileRadius>=.1f&&a.projectileRadius<=5)||a.projectileLifetimeMs<100||a.projectileLifetimeMs>10000):
                        (a.projectileGravity!=0||a.projectileLifetimeMs)))
                        throw std::runtime_error("Catalog vehicle ability");
                }
                // a kit has one power: mana when an ability pays mana, and then no energy ability.
                for(const auto& a:kit.abilities)if(a.spellId&&a.powerType==LocalVehiclePowerType::Mana)kit.powerType=LocalVehiclePowerType::Mana;
                if(kit.powerType==LocalVehiclePowerType::Mana)for(const auto& a:kit.abilities)
                    if(a.spellId&&a.powerType==LocalVehiclePowerType::Energy)throw std::runtime_error("Catalog vehicle kit power");
                if(!any)throw std::runtime_error("Empty catalog vehicle kit");
                next->vehicleKits.push_back(kit);
            }
        }
        // Size metadata catches partial package copies without reading the entire world.
        for(const File* f:files) {
            const auto name=f->path.substr(f->path.find_last_of('/')+1);
            if(!j.at("files").contains(name)||j.at("files").at(name).at("bytes").get<uint64_t>()!=f->bytes)throw std::runtime_error("Catalog file size differs from manifest: "+name);
        }
        for(const auto& s:array(j,"starts",128)) {
            LocalCatalogStart r;r.race=uint8_t(number(s,"race",0,11));r.classId=uint8_t(number(s,"classId",0,11));r.level=uint8_t(number(s,"level",1,80));r.mapId=number(s,"mapId",0,65535);
            if(!r.race||!r.classId||!r.level)throw std::runtime_error("Catalog invalid profile");
            r.x=real(s,"x");r.y=real(s,"y");r.z=real(s,"z");r.orientation=real(s,"orientation",0,100);
            next->starts.push_back(r);
        }
        for(const auto& m:array(j,"maps",4096)) {
            LocalCatalogMap r;r.id=number(m,"id",0,65535);r.spawnCount=number(m,"spawnCount");r.instanceMap=m.value("instanceMap",false);r.upstreamScript=label(m,"upstreamScript",128,true);next->maps.push_back(std::move(r));
        }
        for(const auto& d:array(j,"destinations",4096)) {
            LocalCatalogDestination r;r.id=number(d,"id",0,UINT32_MAX);r.mapId=number(d,"mapId",0,65535);r.name=label(d,"name",128,true);
            r.x=real(d,"x");r.y=real(d,"y");r.z=real(d,"z");r.orientation=real(d,"orientation",0,100);r.instanceMap=d.value("instanceMap",false);next->destinations.push_back(std::move(r));
        }
        next->loaded=true;impl_=std::move(next);return true;
    }catch(const std::exception& e){error=e.what();return false;}
}
bool LocalWorldCatalog::query(uint32_t mapId,float x,float y,float radius,size_t limit,std::vector<LocalNpcSpawn>& result,std::string& error) const {
    return queryImpl(mapId,x,y,0,false,radius,limit,result,error);
}
bool LocalWorldCatalog::query3D(uint32_t mapId,float x,float y,float z,float radius,size_t limit,std::vector<LocalNpcSpawn>& result,std::string& error) const {
    return queryImpl(mapId,x,y,z,true,radius,limit,result,error);
}
bool LocalWorldCatalog::queryImpl(uint32_t mapId,float x,float y,float z,bool useHeight,float radius,size_t limit,std::vector<LocalNpcSpawn>& result,std::string& error) const {
    error.clear();result.clear();impl_->lastRead=0;
    try {
        if(!impl_->loaded)throw std::runtime_error("World catalog not loaded");
        if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z)||!std::isfinite(radius)||std::abs(x)>200000||std::abs(y)>200000||std::abs(z)>200000||radius<0||radius>MaxRadius||limit>MaxResults)throw std::runtime_error("Invalid catalog query bounds");
        if(!limit)return true;
        struct Candidate {float distance;LocalNpcSpawn spawn;bool operator<(const Candidate& b)const{return distance<b.distance||(distance==b.distance&&spawn.id<b.spawn.id);}};
        std::priority_queue<Candidate> nearest;
        const int minX=int(std::floor((x-radius)/CellSize)),maxX=int(std::floor((x+radius)/CellSize));
        const int minY=int(std::floor((y-radius)/CellSize)),maxY=int(std::floor((y+radius)/CellSize));
        std::array<unsigned char,28*64> block{};
        for(int cy=minY;cy<=maxY;++cy)for(int cx=minX;cx<=maxX;++cx) {
            uint64_t offset=0;uint32_t count=0;if(!impl_->cell(mapId,cx,cy,offset,count))continue;
            for(uint32_t at=0;at<count;) {
                const uint32_t n=std::min(uint32_t(64),count-at);impl_->spawns.read(offset+uint64_t(at)*28,block.data(),size_t(n)*28);at+=n;impl_->lastRead+=n;
                for(uint32_t i=0;i<n;++i){const auto* row=block.data()+i*28;LocalNpcSpawn s;
                    s.id=u32(row);s.entry=u32(row+4);s.mapId=u32(row+8);s.x=f32(row+12);s.y=f32(row+16);s.z=f32(row+20);s.orientation=f32(row+24);
                    // WorldObject::InSamePhase: the spawn's phasemask.
                    if(!impl_->phaseSpawns.empty())s.requiredPhaseMask=spawnPhaseMask(s.id);
                    // 2.82: a boardable vehicle template carries its seats.
                    if(const auto* v=impl_->vehicles.empty()?nullptr:vehicleBoarding(s.entry)) {
                        s.vehicleId=v->vehicleId;s.vehicleSeatCount=v->seats;s.vehicleControllerSeat=v->controller;s.vehicleSeatOffsets=v->offsets;
                    }
                    if(!s.id||!s.entry||s.mapId!=mapId||!std::isfinite(s.x)||!std::isfinite(s.y)||!std::isfinite(s.z)||!std::isfinite(s.orientation)||std::abs(s.x)>200000||std::abs(s.y)>200000||std::abs(s.z)>200000||int(std::floor(s.x/CellSize))!=cx||int(std::floor(s.y/CellSize))!=cy)throw std::runtime_error("Invalid catalog spawn record");
                    const float distance=(s.x-x)*(s.x-x)+(s.y-y)*(s.y-y)+(useHeight?(s.z-z)*(s.z-z):0.0f);if(distance>radius*radius)continue;
                    Candidate c{distance,s};if(nearest.size()<limit)nearest.push(c);else if(c<nearest.top()){nearest.pop();nearest.push(c);}
                }
            }
        }
        result.resize(nearest.size());for(size_t i=result.size();i>0;--i){result[i-1]=nearest.top().spawn;nearest.pop();}return true;
    }catch(const std::exception& e){result.clear();error=e.what();return false;}
}
bool LocalWorldCatalog::hasMotion() const { return impl_->loaded&&impl_->hasMotion; }
bool LocalWorldCatalog::spawnMotion(uint32_t guid,LocalSpawnMotion& result) const {
    result={};
    if(!impl_->loaded||!impl_->hasMotion||!guid)return false;
    try {
        uint32_t lo=0,hi=impl_->motionCount;std::array<unsigned char,16> row{};
        while(lo<hi){const uint32_t mid=lo+(hi-lo)/2;impl_->motion.read(16+uint64_t(mid)*16,row.data(),16);
            if(u32(row.data())<guid)lo=mid+1;else hi=mid;}
        if(lo>=impl_->motionCount)return false;
        impl_->motion.read(16+uint64_t(lo)*16,row.data(),16);if(u32(row.data())!=guid)return false;
        result.movementType=row[4];result.currentWaypoint=uint16_t(row[6]|row[7]<<8);result.wanderDistance=f32(row.data()+8);result.pathId=u32(row.data()+12);
        if(result.movementType<1||result.movementType>2||!std::isfinite(result.wanderDistance)||result.wanderDistance<0||result.wanderDistance>1000||
           (result.movementType==2&&!result.pathId)||(result.movementType==1&&result.wanderDistance<=0)){result={};return false;}
        return true;
    }catch(const std::exception&){result={};return false;}
}
bool LocalWorldCatalog::waypointPath(uint32_t pathId,std::vector<LocalWaypointNode>& result,std::string& error) const {
    error.clear();result.clear();
    try {
        if(!impl_->loaded)throw std::runtime_error("World catalog not loaded");
        if(!impl_->hasMotion||!pathId)return false;
        std::vector<unsigned char> blob;
        if(!impl_->paths.getBytes(pathId,blob,24*1024))return false;
        if(blob.size()%24||blob.empty())throw std::runtime_error("Catalog path record");
        result.reserve(blob.size()/24);
        for(size_t at=0;at<blob.size();at+=24) {
            const auto* p=blob.data()+at;LocalWaypointNode node;
            node.x=f32(p);node.y=f32(p+4);node.z=f32(p+8);const float o=f32(p+12);
            node.delayMs=u32(p+16);node.moveType=p[20];node.smooth=p[21]!=0;node.id=uint16_t(p[22]|p[23]<<8);
            if(!std::isfinite(node.x)||!std::isfinite(node.y)||!std::isfinite(node.z)||!std::isfinite(o)||std::abs(node.x)>200000||std::abs(node.y)>200000||std::abs(node.z)>200000||
               node.delayMs>3600000||node.moveType>3)throw std::runtime_error("Invalid catalog waypoint");
            node.hasOrientation=o>-999.f;node.orientation=node.hasOrientation?o:0.f;
            result.push_back(node);
        }
        return true;
    }catch(const std::exception& e){result.clear();error=e.what();return false;}
}
bool LocalWorldCatalog::hasGossip() const { return impl_->loaded&&impl_->hasGossip; }
bool LocalWorldCatalog::gossipOwner(uint32_t entry,LocalGossipOwner& result) const {
    result={};
    if(!impl_->loaded||!impl_->hasGossip||!entry)return false;
    try {
        uint32_t lo=0,hi=impl_->gossipOwnerCount;std::array<unsigned char,12> row{};
        while(lo<hi){const uint32_t mid=lo+(hi-lo)/2;impl_->gossipOwners.read(16+uint64_t(mid)*12,row.data(),12);
            if(u32(row.data())<entry)lo=mid+1;else hi=mid;}
        if(lo>=impl_->gossipOwnerCount)return false;
        impl_->gossipOwners.read(16+uint64_t(lo)*12,row.data(),12);if(u32(row.data())!=entry)return false;
        result.entry=entry;result.menuId=u32(row.data()+4);result.npcFlags=u32(row.data()+8);return true;
    }catch(const std::exception&){result={};return false;}
}
// a use spell's effects (an item's on-use spell, a goober's own spell): the parsed form both share.
static void parseUseEvent(const Json& u,LocalItemDefinition::UseEvent& use) {
    if(!u.is_object())throw std::runtime_error("Catalog event use");
    if(u.contains("reputation")){const auto& r=u.at("reputation");if(!r.is_object())throw std::runtime_error("Catalog item reputation");use.reputationFaction=number(r,"faction",1,65535);use.reputationAmount=number(r,"amount",1,10000);} // 4.1420
    use.userInvisibility=number(u,"userInvisibility",0,UINT32_MAX);if(use.userInvisibility&&use.userInvisibility!=32612u)throw std::runtime_error("Catalog item invisibility"); // 4.1421
    use.userAura=number(u,"userAura",0,UINT32_MAX); // 4.1451
    use.spellId=number(u,"spellId",1,UINT32_MAX);if(u.contains("questComplete"))for(const auto& q:array(u,"questComplete",3)) { // 4.1166
        if(!q.is_number_unsigned()||!q.get<uint64_t>()||q.get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog item quest complete");
        use.questComplete.push_back(uint32_t(q.get<uint64_t>()));
    }
    if(u.contains("flagQuests"))for(const auto& q:array(u,"flagQuests",3)) { // P15 a tracking quest set rewarded
        if(!q.is_number_unsigned()||!q.get<uint64_t>()||q.get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog item flag quest");
        use.flagQuests.push_back(uint32_t(q.get<uint64_t>()));
    }
    use.objectEntry=number(u,"objectEntry",0,UINT32_MAX); // 4.1171
    if(u.contains("objectChoices"))for(const auto& e:array(u,"objectChoices",4)) { // P15 (objectEntry the first choice)
        if(!e.is_number_unsigned()||!e.get<uint64_t>()||e.get<uint64_t>()>UINT32_MAX||!use.objectEntry)throw std::runtime_error("Catalog use object choice");
        use.objectChoices.push_back(uint32_t(e.get<uint64_t>()));
    }
    use.objectDurationMs=number(u,"objectDurationMs",0,86400000);use.objectDest=uint8_t(number(u,"objectDest",0,6)); // 4.1751 6 front right
    use.objectRadius=real(u,"objectRadius",0,50);use.notNearObject=number(u,"notNearObject",0,UINT32_MAX);
    use.notNearDistance=real(u,"notNearDistance",0,200);
    if(u.contains("objectAt")) { // P15 the object's fixed spot (TARGET_DEST_DB)
        const auto& o=u.at("objectAt");if(!o.is_array()||o.size()!=3)throw std::runtime_error("Catalog item use object spot");
        for(size_t k=0;k<3;++k){if(!o[k].is_number()||!std::isfinite(o[k].get<float>()))throw std::runtime_error("Catalog item use object spot");use.objectAt[k]=o[k].get<float>();}
        use.objectAtSet=true;
    }
    if(u.contains("hitEntries"))for(const auto& e:array(u,"hitEntries",8)) { // 4.1172
        if(!e.is_number_unsigned()||!e.get<uint64_t>()||e.get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog item hit entry");
        use.hitEntries.push_back(uint32_t(e.get<uint64_t>()));
    }
    use.hitRange=real(u,"hitRange",0,100);use.hitSpell=number(u,"hitSpell",0,UINT32_MAX); // 4.1334
    use.hitAura=number(u,"hitAura",0,UINT32_MAX); // 4.1434 the hit creature must carry this aura (an implicit-target CONDITION_AURA)
    use.userAuraRequired=number(u,"userAuraRequired",0,UINT32_MAX); // P15 the credits only while the user carries it (then removed)
    use.creditsOnHitEntry=number(u,"creditsOnHitEntry",0,UINT32_MAX); // 4.1823
    use.activeEvent=number(u,"activeEvent",0,65535); // 4.1344 CONDITION_ACTIVE_EVENT
    if(u.contains("reagents"))for(const auto& r:array(u,"reagents",8))use.reagents.push_back(stack(r)); // 4.1192
    if(u.contains("totems"))for(const auto& t:array(u,"totems",2)) { // 4.1694
        if(!t.is_number_unsigned()||!t.get<uint64_t>()||t.get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog item totem");
        use.totems.push_back(uint32_t(t.get<uint64_t>()));
    }
    use.notQuestComplete=number(u,"notQuestComplete",0,UINT32_MAX);
    if(u.contains("teleport")) { // 4.1395
        const auto& t=u.at("teleport");use.teleport=true;use.teleportMapId=number(t,"mapId",0,UINT32_MAX);
        use.teleportX=real(t,"x");use.teleportY=real(t,"y");use.teleportZ=real(t,"z");use.teleportO=real(t,"orientation",-7,7);
    }
    if(u.contains("returnTeleport")) { // 4.1896
        const auto& t=u.at("returnTeleport");use.returnTeleport=true;use.returnMapId=number(t,"mapId",0,UINT32_MAX);
        use.returnX=real(t,"x");use.returnY=real(t,"y");use.returnZ=real(t,"z");use.returnO=real(t,"orientation",-7,7);
        if(!use.teleport)throw std::runtime_error("Catalog item return teleport without a teleport");
    }
    if(u.contains("branches")) { // 4.1402
        use.branchMapId=number(u,"branchMapId",0,UINT32_MAX);
        for(const auto& b:array(u,"branches",8)) {
            LocalItemDefinition::UseEvent::Branch r;r.x=real(b,"x");r.y=real(b,"y");r.z=real(b,"z");
            r.quest=number(b,"quest",0,UINT32_MAX);r.aura=number(b,"aura",0,UINT32_MAX);r.summon=number(b,"summon",0,UINT32_MAX);r.area=number(b,"area",0,UINT32_MAX);use.branches.push_back(r); // 4.1437 area
        }
    }
    use.expireMs=number(u,"expireMs",0,60000);use.expireEntry=number(u,"expireEntry",0,UINT32_MAX); // 4.1398
    // P15 the Boon of Life's expiry (expireDisplayId, expireHeal, expireDataSet / Type / Value, expireTalk) and its application (expireAttack)
    use.expireDisplayId=number(u,"expireDisplayId",0,UINT32_MAX);use.expireHeal=u.value("expireHeal",false);use.expireAttack=u.value("expireAttack",false);
    use.expireTalk=u.value("expireTalk",false);use.expireDataSet=u.value("expireDataSet",false);
    use.expireDataType=number(u,"expireDataType",0,UINT32_MAX);use.expireDataValue=number(u,"expireDataValue",0,UINT32_MAX);
    use.creatureDelayMs=number(u,"creatureDelayMs",0,60000);use.targetHit=u.value("targetHit",false); // 4.1394
    use.spawnGuid=number(u,"spawnGuid",0,UINT32_MAX); // 4.1392
    if(use.spawnGuid) {
        use.spawnMapId=number(u,"spawnMapId",0,UINT32_MAX);use.spawnX=real(u,"spawnX");use.spawnY=real(u,"spawnY");use.spawnZ=real(u,"spawnZ");
        use.spawnOpenMs=number(u,"spawnOpenMs",0,600000);use.spawnRange=real(u,"spawnRange",0,100);use.spawnActiveDistance=real(u,"spawnActiveDistance",0,100);
        if(!use.spawnOpenMs==!(use.spawnActiveDistance>0))throw std::runtime_error("Catalog item use object state");
    }
    if(u.contains("credits"))for(const auto& e:array(u,"credits",3)) { // 4.1190
        if(!e.is_number_unsigned()||!e.get<uint64_t>()||e.get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog use credit");
        use.credits.push_back(uint32_t(e.get<uint64_t>()));
    }
    use.creatureEntry=number(u,"creatureEntry",0,UINT32_MAX); // 4.1175
    if(u.contains("creatureChoices"))for(const auto& e:array(u,"creatureChoices",4)) { // 4.1780
        if(!e.is_number_unsigned()||!e.get<uint64_t>()||e.get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog use summon choice");
        use.creatureChoices.push_back(uint32_t(e.get<uint64_t>()));
    }
    use.inWater=u.value("inWater",false); // 4.1780
    use.areaGroupId=uint16_t(number(u,"areaGroupId",0,65535)); // 4.1178
    use.creatureDurationMs=number(u,"creatureDurationMs",0,86400000);use.creatureDest=uint8_t(number(u,"creatureDest",0,6)); // 4.1751 6 front right
    use.castRange=real(u,"castRange",0,100);use.notNearCreature=number(u,"notNearCreature",0,UINT32_MAX); // 4.1182
    use.notNearCreatureDistance=real(u,"notNearCreatureDistance",0,200);
    if(u.contains("notNearCreatureMore"))for(const auto& t:array(u,"notNearCreatureMore",3)) { // 4.1751
        if(!t.is_number_unsigned()||!t.get<uint64_t>()||t.get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog item absent creature");
        use.notNearCreatureMore.push_back(uint32_t(t.get<uint64_t>()));
    }
    use.instanceOnceBoss=number(u,"instanceOnceBoss",0,64); // P16
    use.nearCreature=number(u,"nearCreature",0,UINT32_MAX);use.nearCreatureDistance=real(u,"nearCreatureDistance",0,200); // 4.1307
    use.nearCreatureDead=u.value("nearCreatureDead",false);
    if(u.contains("nearCreatureAlts"))for(const auto& e:array(u,"nearCreatureAlts",8)) { // 4.1657
        if(!e.is_number_unsigned()||!e.get<uint64_t>()||e.get<uint64_t>()>UINT32_MAX||!use.nearCreature)throw std::runtime_error("Catalog item near creature");
        use.nearCreatureAlts.push_back(uint32_t(e.get<uint64_t>()));
    }
    use.tameQuest=number(u,"tameQuest",0,UINT32_MAX);use.tameMs=number(u,"tameMs",0,60000);use.tameCharmMs=number(u,"tameCharmMs",0,3600000); // 4.1297
    use.targetEntry=number(u,"targetEntry",0,UINT32_MAX);use.targetEntryAlt=number(u,"targetEntryAlt",0,UINT32_MAX);use.targetEntryAlt2=number(u,"targetEntryAlt2",0,UINT32_MAX);use.targetDead=u.value("targetDead",false);use.targetAny=u.value("targetAny",false); // 4.1334
    use.targetHealthBelowPct=uint8_t(number(u,"targetHealthBelowPct",0,100)); // 4.1520
    use.creatureCount=uint8_t(number(u,"creatureCount",1,8));use.creatureRadius=real(u,"creatureRadius",0,50);
    use.creatureCompanion=u.contains("creatureCompanion")&&u.at("creatureCompanion").is_boolean()&&u.at("creatureCompanion").get<bool>(); // 4.1216
    use.creatureVehicle=u.contains("creatureVehicle")&&u.at("creatureVehicle").is_boolean()&&u.at("creatureVehicle").get<bool>(); // 4.1226
    use.possessTarget=u.value("possessTarget",false); // 4.1629
    use.targetKill=u.value("targetKill",false); // 4.1763
    use.holidayGame=uint8_t(number(u,"holidayGame",0,1)); // P15 1: the torch catching
    use.creaturePossess=u.value("creaturePossess",false);use.creaturePossessMs=number(u,"creaturePossessMs",0,3600000);use.creaturePossessPhase=number(u,"creaturePossessPhase",0,UINT32_MAX); // 4.1428
    use.creditDelayMs=number(u,"creditDelayMs",0,3600000); // 4.1414 the credits at an aura's removal
    if(use.returnTeleport&&!use.creditDelayMs)throw std::runtime_error("Catalog item return teleport without its delay"); // 4.1896
    if(u.contains("creatureAt")) { // 4.1414 a script's fixed summon spot
        const auto& o=u.at("creatureAt");if(!o.is_array()||o.size()!=3)throw std::runtime_error("Catalog item use summon spot");
        for(size_t k=0;k<3;++k){if(!o[k].is_number()||!std::isfinite(o[k].get<float>()))throw std::runtime_error("Catalog item use summon spot");use.creatureAt[k]=o[k].get<float>();}
        use.creatureAtSet=true;
    }
    if(u.contains("creatureOffset")) { // 4.1218
        const auto& o=u.at("creatureOffset");if(!o.is_array()||o.size()!=3)throw std::runtime_error("Catalog item use offset");
        for(size_t k=0;k<3;++k){if(!o[k].is_number())throw std::runtime_error("Catalog item use offset");use.creatureOffset[k]=std::clamp(o[k].get<float>(),-50.f,50.f);}
    }
    if(use.creatureEntry&&!use.creatureCount)throw std::runtime_error("Catalog item summon count");
    if(!use.hitEntries.empty()&&use.hitRange<=0)throw std::runtime_error("Catalog item hit range");
    if(u.contains("carry")) { // 4.1667
        const auto& a=u.at("carry");if(!a.is_object())throw std::runtime_error("Catalog item carry");
        use.carryEntry=number(a,"entry",1,UINT32_MAX);use.carrySpell=number(a,"spell",1,UINT32_MAX);use.carryDelayMs=number(a,"delayMs",0,60000);
        use.carryTickMs=number(a,"tickMs",100,60000);use.carryMs=number(a,"durationMs",100,3600000);use.carryRange=real(a,"range",1,100);
        if(use.carryRange<1||!use.targetEntry)throw std::runtime_error("Catalog item carry");
    }
    if(u.contains("hitObjects")) { // 4.1700
        for(const auto& e:array(u,"hitObjects",8)) {
            if(!e.is_number_unsigned()||!e.get<uint64_t>()||e.get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog item hit object");
            use.hitObjects.push_back(uint32_t(e.get<uint64_t>()));
        }
        use.hitObjectRange=real(u,"hitObjectRange",1,100);use.hitObjectArea=u.value("hitObjectArea",false);
    }
    use.eventId=number(u,"eventId",use.hitObjects.empty()&&use.questComplete.empty()&&!use.spawnGuid&&!use.expireEntry&&!use.expireDisplayId&&!use.targetHit&&use.branches.empty()&&!use.objectEntry&&use.hitEntries.empty()&&!use.creatureEntry&&use.creatureChoices.empty()&&use.credits.empty()&&!use.tameQuest&&!use.possessTarget&&!use.targetKill&&!use.carryEntry?1:0,UINT32_MAX);
    use.cooldownMs=number(u,"cooldownMs",0,86400000);use.castMs=number(u,"castMs",0,60000);
    use.consume=u.value("consume",false);use.targetSelf=u.value("targetSelf",false);
    use.charges=uint8_t(number(u,"charges",0,255)); // P15
    if(u.contains("focus"))for(const auto& f:array(u,"focus",256)) {
        LocalItemDefinition::UseCreateFocus place;place.mapId=number(f,"mapId",0,UINT32_MAX);
        place.x=real(f,"x");place.y=real(f,"y");place.z=real(f,"z");
        place.radius=real(f,"radius",10,50);if(place.radius<1)throw std::runtime_error("Catalog spell focus radius");place.phaseMask=number(f,"phaseMask",0,UINT32_MAX);place.objectEntry=number(f,"objectEntry",0,UINT32_MAX); /* 4.1980 */ /* 4.1462 */use.focus.push_back(place);
    }
}
bool LocalWorldCatalog::gameObjectGossipOwner(uint32_t entry,LocalGossipOwner& result) const {
    result={};
    if(!impl_->loaded||!impl_->hasGossip||!impl_->gossipGoOwners.bytes||!entry)return false;
    try {
        uint32_t lo=0,hi=impl_->gossipGoOwnerCount;std::array<unsigned char,8> row{};
        while(lo<hi){const uint32_t mid=lo+(hi-lo)/2;impl_->gossipGoOwners.read(16+uint64_t(mid)*8,row.data(),8);
            if(u32(row.data())<entry)lo=mid+1;else hi=mid;}
        if(lo>=impl_->gossipGoOwnerCount)return false;
        impl_->gossipGoOwners.read(16+uint64_t(lo)*8,row.data(),8);if(u32(row.data())!=entry)return false;
        result.entry=entry;result.menuId=u32(row.data()+4);result.npcFlags=0;return result.menuId!=0;
    }catch(const std::exception&){result={};return false;}
}
namespace {
/// A bounds-checked cursor over a gossip pack record.
struct GossipCursor {
    const std::vector<unsigned char>& b;size_t at=0;
    uint8_t u8(){if(at+1>b.size())throw std::runtime_error("Catalog gossip record");return b[at++];}
    uint16_t u16(){if(at+2>b.size())throw std::runtime_error("Catalog gossip record");const uint16_t v=uint16_t(b[at]|b[at+1]<<8);at+=2;return v;}
    uint32_t u32(){if(at+4>b.size())throw std::runtime_error("Catalog gossip record");const uint32_t v=wowee::game::u32(b.data()+at);at+=4;return v;}
    float f32(){if(at+4>b.size())throw std::runtime_error("Catalog gossip record");const float v=wowee::game::f32(b.data()+at);at+=4;return v;}
    std::string text(){const auto n=u16();if(at+n>b.size()||n>4096)throw std::runtime_error("Catalog gossip text");std::string s(reinterpret_cast<const char*>(b.data()+at),n);at+=n;
        if(s.find('\0')!=std::string::npos)throw std::runtime_error("Catalog gossip text");return s;}
    std::vector<LocalGossipCondition> conditions(){const auto n=u8();std::vector<LocalGossipCondition> out;out.reserve(n);
        for(unsigned i=0;i<n;++i){LocalGossipCondition c;c.type=u8();c.elseGroup=u8();c.negative=u8()!=0;c.value1=u32();c.value2=u32();c.value3=u32();out.push_back(c);}return out;}
};
}
bool LocalWorldCatalog::gossipMenu(uint32_t menuId,LocalGossipMenu& result,std::string& error) const {
    error.clear();result={};
    try {
        if(!impl_->loaded)throw std::runtime_error("World catalog not loaded");
        if(!impl_->hasGossip)return false;
        std::vector<unsigned char> blob;
        if(!impl_->gossipMenus.getBytes(menuId,blob,256*1024))return false;
        GossipCursor c{blob};result.id=menuId;
        const auto texts=c.u16();if(texts>64)throw std::runtime_error("Catalog gossip menu");
        for(unsigned i=0;i<texts;++i){LocalGossipMenuText t;t.textId=c.u32();t.conditions=c.conditions();result.texts.push_back(std::move(t));}
        const auto options=c.u16();if(options>64)throw std::runtime_error("Catalog gossip menu");
        for(unsigned i=0;i<options;++i){LocalGossipOption o;o.id=c.u16();o.icon=c.u8();o.type=c.u8();o.npcFlag=c.u32();o.actionMenuId=c.u32();o.boxMoney=c.u32();o.boxCoded=c.u8()!=0;
            o.text=c.text();o.boxText=c.text();o.conditions=c.conditions();result.options.push_back(std::move(o));}
        if(c.at!=blob.size())throw std::runtime_error("Catalog gossip menu");
        return true;
    }catch(const std::exception& e){result={};error=e.what();return false;}
}
bool LocalWorldCatalog::gossipText(uint32_t textId,LocalGossipText& result,std::string& error) const {
    error.clear();result={};
    try {
        if(!impl_->loaded)throw std::runtime_error("World catalog not loaded");
        if(!impl_->hasGossip)return false;
        std::vector<unsigned char> blob;
        if(!impl_->gossipTexts.getBytes(textId,blob,256*1024))return false;
        GossipCursor c{blob};result.id=textId;
        const auto variants=c.u8();if(!variants||variants>8)throw std::runtime_error("Catalog gossip text");
        for(unsigned i=0;i<variants;++i){LocalGossipTextVariant v;v.probability=c.f32();v.language=c.u8();v.maleText=c.text();v.femaleText=c.text();
            for(auto& e:v.emotes)e=c.u16();
            if(!std::isfinite(v.probability)||v.probability<0)throw std::runtime_error("Catalog gossip text");
            result.variants.push_back(std::move(v));}
        if(c.at!=blob.size())throw std::runtime_error("Catalog gossip text");
        return true;
    }catch(const std::exception& e){result={};error=e.what();return false;}
}
bool LocalWorldCatalog::hasObjects() const { return impl_->loaded&&impl_->hasObjects; }
bool LocalWorldCatalog::hasQuestObjects() const { return impl_->loaded&&impl_->hasQuestObjects; }
uint32_t LocalWorldCatalog::spawnPhaseMask(uint32_t guid) const {
    if(!impl_->loaded)return 1;
    const auto& rows=impl_->phaseSpawns;
    const auto it=std::lower_bound(rows.begin(),rows.end(),std::make_pair(guid,0u));
    return it!=rows.end()&&it->first==guid?it->second:1u;
}
const LocalWorldCatalog::VehicleBoarding* LocalWorldCatalog::vehicleBoarding(uint32_t entry) const {
    if(!impl_->loaded)return nullptr;
    const auto& rows=impl_->vehicles;
    const auto it=std::lower_bound(rows.begin(),rows.end(),entry,[](const VehicleBoarding& v,uint32_t e){return v.entry<e;});
    return it!=rows.end()&&it->entry==entry?&*it:nullptr;
}
const std::vector<LocalVehicleKit>& LocalWorldCatalog::vehicleKits() const {
    static const std::vector<LocalVehicleKit> none;
    return impl_->loaded?impl_->vehicleKits:none;
}
const std::vector<LocalWorldCatalog::PhaseArea>& LocalWorldCatalog::phaseAreas() const {
    static const std::vector<PhaseArea> none;
    return impl_->loaded?impl_->phaseAreas:none;
}
std::vector<uint32_t> LocalWorldCatalog::spawnEvents(uint32_t guid) const {
    std::vector<uint32_t> out;
    if(!impl_->loaded)return out;
    const auto& rows=impl_->eventSpawns;
    for(auto it=std::lower_bound(rows.begin(),rows.end(),std::make_pair(guid,0u));it!=rows.end()&&it->first==guid;++it)out.push_back(it->second);
    return out;
}
uint32_t LocalWorldCatalog::spawnEvent(uint32_t guid) const {
    if(!impl_->loaded)return 0;
    const auto& rows=impl_->eventSpawns;
    const auto it=std::lower_bound(rows.begin(),rows.end(),std::make_pair(guid,0u));
    return it!=rows.end()&&it->first==guid?it->second:0;
}
bool LocalWorldCatalog::questObjectsNear(uint32_t mapId,float x,float y,float radius,size_t limit,std::vector<uint32_t>& result) const {
    result.clear();
    if(!impl_->loaded||!impl_->hasQuestObjects||!std::isfinite(x)||!std::isfinite(y)||!(radius>0))return false;
    radius=std::min(radius,MaxRadius);
    const auto& rows=impl_->questObjectRows;
    auto it=std::lower_bound(rows.begin(),rows.end(),mapId,[](const auto& row,uint32_t map){return row.map<map;});
    std::vector<std::pair<float,uint32_t>> found;
    for(;it!=rows.end()&&it->map==mapId;++it) {
        const float dx=it->x-x,dy=it->y-y,d=dx*dx+dy*dy;
        if(d<=radius*radius)found.emplace_back(d,it->id);
    }
    std::sort(found.begin(),found.end());
    for(const auto& f:found){if(result.size()>=std::min(limit,MaxResults*8))break;result.push_back(f.second);}
    return true;
}
bool LocalWorldCatalog::instanceObjectsNear(uint32_t mapId,float x,float y,float radius,size_t limit,std::vector<uint32_t>& result) const {
    result.clear();
    if(!impl_->loaded||!impl_->hasInstanceObjects||!std::isfinite(x)||!std::isfinite(y)||!(radius>0))return false;
    radius=std::min(radius,MaxRadius);
    const auto& rows=impl_->instanceObjectRows;
    auto it=std::lower_bound(rows.begin(),rows.end(),mapId,[](const auto& row,uint32_t map){return row.map<map;});
    std::vector<std::pair<float,uint32_t>> found;
    for(;it!=rows.end()&&it->map==mapId;++it) {
        const float dx=it->x-x,dy=it->y-y,d=dx*dx+dy*dy;
        if(d<=radius*radius)found.emplace_back(d,it->id);
    }
    std::sort(found.begin(),found.end());
    for(const auto& f:found){if(result.size()>=std::min(limit,MaxResults*8))break;result.push_back(f.second);}
    return true;
}
bool LocalWorldCatalog::instanceObjectsOnMap(uint32_t mapId,std::vector<uint32_t>& result) const {
    result.clear();
    if(!impl_->loaded||!impl_->hasInstanceObjects)return false;
    const auto& rows=impl_->instanceObjectRows;
    for(auto it=std::lower_bound(rows.begin(),rows.end(),mapId,[](const auto& row,uint32_t map){return row.map<map;});it!=rows.end()&&it->map==mapId;++it)
        result.push_back(it->id);
    return true;
}
bool LocalWorldCatalog::instanceObject(uint32_t id,LocalGameObject& result,std::string& error) const {
    error.clear();result={};
    try {
        if(!impl_->loaded)throw std::runtime_error("World catalog not loaded");
        if(!impl_->hasInstanceObjects||!(id&kLocalInstanceObjectIdBit)||(id&0x40000000u))return false;
        Json j;if(!impl_->instanceObjects.get(id,j))return false;
        LocalGameObject o;o.id=number(j,"id",0,UINT32_MAX);if(o.id!=id)throw std::runtime_error("Catalog instance object ID mismatch");
        // displayId 0: a model-less open-world script spell focus (the Greater Moonlight Spell Focus), decorative only.
        o.entry=number(j,"entry",1,UINT32_MAX);o.name=label(j,"name",96);o.displayId=number(j,"displayId",0,UINT32_MAX);
        if(!o.displayId&&(label(j,"kind",16)!="decorative"||!j.value("world",false)))throw std::runtime_error("Catalog instance object display");
        o.mapId=number(j,"mapId",0,65535);o.x=real(j,"x");o.y=real(j,"y");o.z=real(j,"z");o.orientation=real(j,"orientation",0,100);
        o.scale=real(j,"scale",1,30);if(o.scale<0.01f)throw std::runtime_error("Catalog instance object scale"); // P16 up to 30 (gameobject_template size); 4.1168 the 0.05 herbs (Blood Mushroom, Fulgor Spore)
        o.instanceObject=true;o.catalogObject=false;o.worldObject=j.value("world",false); // 4.1103
        o.spawnMask=uint8_t(number(j,"spawnMask",0,15)); // 4.1452 gameobject.spawnMask of a spawn not in every mode of its map
        o.requiredPhaseMask=number(j,"phaseMask",0,UINT32_MAX); // 4.1601 gameobject.phaseMask of a spawn of another phase (InSamePhase)
        o.gossipMenuId=number(j,"gossipMenuId",0,UINT32_MAX);
        o.eventId=number(j,"event",0,65535); // 4.1562 an instance quest giver of one world event (the Pumpkin Shrine)
        if(j.contains("rotation")) { // P16 a tilted spawn's quaternion (x, y, z, w), unit length
            const auto& q=array(j,"rotation",4);if(q.size()!=4)throw std::runtime_error("Catalog instance object rotation");
            float n=0;for(size_t k=0;k<4;++k){if(!q[k].is_number())throw std::runtime_error("Catalog instance object rotation");o.rotation[k]=q[k].get<float>();n+=o.rotation[k]*o.rotation[k];}
            if(!(std::abs(n-1.f)<1e-3f))throw std::runtime_error("Catalog instance object rotation length");
        }
        const auto kind=label(j,"kind",16);
        if(kind=="decorative")o.kind=LocalGameObjectKind::Decorative;
        else if(kind=="door"||kind=="button"||kind=="goober") {
            o.kind=kind=="door"?LocalGameObjectKind::Door:kind=="button"?LocalGameObjectKind::Button:LocalGameObjectKind::Goober;
            o.initialOpen=j.value("open",false);o.flags=number(j,"flags",0,UINT32_MAX);
            o.autoCloseMs=number(j,"autoCloseMs",0,86400000);o.playerUsable=j.value("usable",false);o.blocking=j.value("blocking",false);
            // 3.07: a scripted object's lock key and a goober's quest gate (data1).
            o.keyItemId=number(j,"keyItem",0,UINT32_MAX);
            if(o.kind==LocalGameObjectKind::Goober)o.questGate=number(j,"questId",0,UINT32_MAX);
            if(o.kind==LocalGameObjectKind::Goober)o.useEventId=number(j,"useEvent",0,UINT32_MAX); // 4.1164
        } else if(kind=="questgiver") {
            // GAMEOBJECT_TYPE_QUESTGIVER of an instance: the quests the
            // reference starts and ends at it (the catalog's among them count).
            o.kind=LocalGameObjectKind::QuestGiver;o.useRadius=10;o.playerUsable=true;
            for(const auto& id:array(j,"questStarts",64))o.questStarts.push_back(uint32_t(id.get<uint64_t>()));
            for(const auto& id:array(j,"questEnds",64))o.questEnds.push_back(uint32_t(id.get<uint64_t>()));
            if(o.questStarts.empty()&&o.questEnds.empty()&&!o.gossipMenuId)
                throw std::runtime_error("Catalog instance quest giver");
        } else if(kind=="chest") {
            // GAMEOBJECT_TYPE_CHEST of an instance: looted once per
            // instance (its state is the instance's), the loot rolled as a
            // quest chest's; it returns after its respawn delay, a chest
            // that stays refills.
            o.kind=LocalGameObjectKind::Chest;o.playerUsable=j.value("usable",false);
            o.useEventId=number(j,"useEvent",0,UINT32_MAX); // 4.1164 its looted event
            o.keyItemId=number(j,"keyItem",0,UINT32_MAX); // 4.1194 its lock's key (LOCK_KEY_ITEM)
            o.respawnMs=number(j,"respawnMs",0,86400000);o.persistent=j.value("persistent",false);o.questLootOnly=j.value("questLootOnly",false);
            o.initiallyDespawned=j.value("despawned",false); // 4.1452 a negative spawntimesecs: absent until a script respawns it
            o.flags=number(j,"flags",0,0x12); // 4.1452 GO_FLAG_LOCKED / NOT_SELECTABLE until its encounter's script clears them
            // its linked trap (patch_quest_catalog's 4.1118 / 4.1193 forms).
            o.chestTrapSpell=number(j,"trapSpell",0,UINT32_MAX);
            if(o.chestTrapSpell&&!localChestTrapCast(o.chestTrapSpell))throw std::runtime_error("Catalog instance chest trap");
            if(j.contains("trapSummon")) {
                const auto& s=j.at("trapSummon");if(!s.is_object())throw std::runtime_error("Catalog instance chest trap summon");
                o.trapSummonEntry=number(s,"entry",1,UINT32_MAX);o.trapSummonCount=uint8_t(number(s,"count",1,3));
                if(s.contains("entries")) { // P16 one creature per summon effect
                    const auto& list=array(s,"entries",3);if(list.size()!=o.trapSummonCount)throw std::runtime_error("Catalog trap summon entries");
                    for(size_t k=0;k<list.size();++k){if(!list[k].is_number_unsigned()||!list[k].get<uint64_t>()||list[k].get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog trap summon entry");
                        o.trapSummonEntries[k]=list[k].get<uint32_t>();}
                }
                if(s.contains("chances")) { // P16 each summon's chance
                    const auto& list=array(s,"chances",3);if(list.size()!=o.trapSummonCount)throw std::runtime_error("Catalog trap summon chances");
                    for(size_t k=0;k<list.size();++k){if(!list[k].is_number_unsigned()||!list[k].get<uint64_t>()||list[k].get<uint64_t>()>100)throw std::runtime_error("Catalog trap summon chance");
                        o.trapSummonChances[k]=uint8_t(list[k].get<uint32_t>());}
                }
                o.trapSummonDurationMs=number(s,"durationMs",0,86400000);o.trapSummonChancePct=uint8_t(number(s,"chancePct",100,100));
                if(!o.trapSummonChancePct)throw std::runtime_error("Catalog instance chest trap summon chance");
                o.trapSummonRadius=real(s,"radius",0,100);if(o.trapSummonRadius<0)throw std::runtime_error("Catalog instance chest trap summon radius"); // P16
            }
            // a herb or ore node of an instance (a herbalism / mining lock): the skill and tools its use needs.
            if(j.value("resource",false)) {
                o.kind=LocalGameObjectKind::Resource;o.requiredSkillId=number(j,"requiredSkillId",1,65535);o.requiredSkill=number(j,"requiredSkill",0,450);
                if(j.contains("toolItemIds"))for(const auto& id:array(j,"toolItemIds",kLocalMaxGameObjectToolItems)) {
                    if(!id.is_number_unsigned()||!id.get<uint64_t>()||id.get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog instance resource tool");
                    o.toolItemIds.push_back(id.get<uint32_t>());
                }
            }
            // P16 a `lootId` names a table of up to kLocalMaxSharedLootRows rows in oloot.pack (the quest chests' 4.1119 form):
            // the Large Solid / Iron Bound Chests of the Scarlet Monastery and Stratholme.
            Json lootSource=j;
            const uint32_t sharedId=number(j,"lootId",0,UINT32_MAX);
            if(sharedId) {
                std::vector<unsigned char> bytes;
                if(!impl_->hasSharedLoot||!impl_->sharedLoot.getBytes(sharedId,bytes,Impl::kSharedLootRecordBytes))throw std::runtime_error("Catalog instance chest shared loot");
                lootSource=Json::parse(std::string(bytes.begin(),bytes.end()));
            }
            const size_t maxLootRows=sharedId?kLocalMaxSharedLootRows:kLocalMaxGameObjectLootRows;
            const auto lootRows=[&](const Json& list) {
                std::vector<LocalGameObjectLootRow> out;
                if(!list.is_array()||list.size()>maxLootRows)throw std::runtime_error("Catalog instance chest loot rows");
                for(const auto& row:list) {
                    LocalGameObjectLootRow loot;loot.reference=number(row,"reference",0,UINT32_MAX); // 4.1442 a reference_loot_template row
                    loot.itemId=loot.reference?0:number(row,"itemId",1,UINT32_MAX);
                    loot.chance=real(row,"chance",100,100);if(loot.chance<0)throw std::runtime_error("Catalog instance chest chance");loot.group=uint8_t(number(row,"group",0,255));
                    loot.minCount=uint16_t(number(row,"minCount",1,255));loot.maxCount=uint16_t(number(row,"maxCount",loot.minCount,255));
                    loot.questRequired=row.value("questRequired",false);out.push_back(loot);
                }
                return out;
            };
            o.lootTable=lootRows(lootSource.contains("lootTable")?lootSource.at("lootTable"):Json::array());
            if(lootSource.contains("lootRefs")) { // 4.1442 the references a row names (patch_quest_catalog's 4.1116 form)
                const auto& refs=lootSource.at("lootRefs");if(!refs.is_object()||refs.size()>256)throw std::runtime_error("Catalog instance chest loot references");
                for(const auto& [key,list]:refs.items()) {
                    const auto refId=std::stoul(key);if(!refId||refId>UINT32_MAX||std::to_string(refId)!=key)throw std::runtime_error("Catalog instance chest loot reference id");
                    o.lootRefs[uint32_t(refId)]=lootRows(list);
                }
            }
            const bool tableOk=o.lootRefs.empty()?validLocalGameObjectLootTable(o.lootTable,maxLootRows):validLocalCreatureLootTable(o.lootTable,o.lootRefs,maxLootRows);
            const auto questRow=[&]{
                if(std::any_of(o.lootTable.begin(),o.lootTable.end(),[](const auto& r){return r.questRequired;}))return true;
                for(const auto& [refId,rows]:o.lootRefs)if(std::any_of(rows.begin(),rows.end(),[](const auto& r){return r.questRequired;}))return true;
                return false;};
            // P16 an empty table is a chest without loot (Player::SendLoot fills nothing): its use is its linked trap, or nothing.
            const bool lootless=o.lootTable.empty()&&o.lootRefs.empty()&&!sharedId;
            if((o.lootTable.empty()&&!lootless)||(!lootless&&!tableOk)||(o.questLootOnly&&!questRow()))
                throw std::runtime_error("Catalog instance chest loot");
        } else throw std::runtime_error("Catalog instance object kind");
        result=std::move(o);return true;
    }catch(const std::exception& e){result={};error=e.what();return false;}
}
bool LocalWorldCatalog::questObject(uint32_t id,LocalGameObject& result,std::string& error) const {
    error.clear();result={};
    try {
        if(!impl_->loaded)throw std::runtime_error("World catalog not loaded");
        if(!impl_->hasQuestObjects||!(id&0x40000000u))return false;
        Json j;if(!impl_->questObjects.get(id,j))return false;
        LocalGameObject o;o.id=number(j,"id",0,UINT32_MAX);if(o.id!=id)throw std::runtime_error("Catalog quest object ID mismatch");
        o.entry=number(j,"entry",1,UINT32_MAX);o.name=label(j,"name",96);o.displayId=number(j,"displayId",1,UINT32_MAX);
        o.mapId=number(j,"mapId",0,65535);o.x=real(j,"x");o.y=real(j,"y");o.z=real(j,"z");o.orientation=real(j,"orientation",0,100);
        o.scale=real(j,"scale",1,100);if(o.scale<0.01f)throw std::runtime_error("Catalog quest object scale"); /* 4.1835 up to 20: the ported Scourge Enclosure (14.61); P15 up to 100: Hodir's Helm 192080 (Polishing the Helm 13006) */o.kind=LocalGameObjectKind::Chest;o.catalogObject=true;
        o.eventId=number(j,"event",0,65535);
        if(j.contains("events")) { // 4.1795 the further game_events it stands in (patch_quest_catalog.object_event)
            if(!o.eventId)throw std::runtime_error("Catalog quest object events without event");
            for(const auto& e:array(j,"events",8)) {
                if(!e.is_number_unsigned()||!e.get<uint64_t>()||e.get<uint64_t>()>65535)throw std::runtime_error("Catalog quest object event");
                o.extraEventIds.push_back(uint16_t(e.get<uint64_t>()));
            }
        }
        o.requiredPhaseMask=number(j,"phaseMask",0,UINT32_MAX); // 4.1067 a chest of another phase (InSamePhase)
        // 2.71: a quest giver carries the quests it starts and ends, no loot.
        // 2.72: a goober used for a quest objective (KillCreditGO).
        if(j.value("kind",std::string("chest"))=="goober") {
            o.kind=LocalGameObjectKind::Goober;o.questGate=number(j,"questId",0,UINT32_MAX);o.respawnMs=number(j,"respawnMs",0,3600000);
            o.keyItemId=number(j,"keyItem",0,UINT32_MAX); // 4.1096 its lock's key (LOCK_KEY_ITEM)
            o.useEventId=number(j,"useEvent",0,UINT32_MAX); // 4.1164
            o.keyQuestId=number(j,"keyQuest",0,UINT32_MAX);o.keyConsume=j.value("keyConsume",false); // 4.1407 the key's QUEST_COMPLETE
            o.simonCluster=j.value("simonCluster",false); // 4.1744 go_simon_cluster
            o.ribbonPole=j.value("ribbonPole",false); // 4.1800 spell_midsummer_ribbon_pole
            o.blastenheimerCannon=j.value("cannon",false); // 4.1819 the Blastenheimer cannons (local_holiday.hpp)
            if(o.blastenheimerCannon&&!localBlastenheimerCannon(o.entry))throw std::runtime_error("Catalog quest goober cannon");
            if(j.contains("useSpell"))parseUseEvent(j.at("useSpell"),o.useSpell); // 4.1186 its data10 spell
            o.useNeedItemId=number(j,"useNeedItem",0,UINT32_MAX);o.useNeedItemCount=uint16_t(number(j,"useNeedCount",0,250)); // 4.1762
            if(j.contains("createItem")) { // 4.1347 its data10 spell's CREATE_ITEM
                const auto& ci=j.at("createItem");if(!ci.is_object())throw std::runtime_error("Catalog quest object create");
                o.createItemId=number(ci,"itemId",1,UINT32_MAX);o.createItemCount=uint16_t(number(ci,"count",1,20));
                o.createCostItemId=number(ci,"costItem",0,UINT32_MAX);o.createCostCount=uint16_t(number(ci,"costCount",0,250)); // 4.1742 the reagent
            }
            if(j.contains("trapSummon")) { // 4.1431 its linked trap's summon (the Cursed Eggs' hatchlings)
                const auto& s=j.at("trapSummon");if(!s.is_object())throw std::runtime_error("Catalog quest goober trap summon");
                o.trapSummonEntry=number(s,"entry",1,UINT32_MAX);o.trapSummonCount=uint8_t(number(s,"count",1,3));
                if(s.contains("entries")) { // P16 one creature per summon effect
                    const auto& list=array(s,"entries",3);if(list.size()!=o.trapSummonCount)throw std::runtime_error("Catalog trap summon entries");
                    for(size_t k=0;k<list.size();++k){if(!list[k].is_number_unsigned()||!list[k].get<uint64_t>()||list[k].get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog trap summon entry");
                        o.trapSummonEntries[k]=list[k].get<uint32_t>();}
                }
                if(s.contains("chances")) { // P16 each summon's chance
                    const auto& list=array(s,"chances",3);if(list.size()!=o.trapSummonCount)throw std::runtime_error("Catalog trap summon chances");
                    for(size_t k=0;k<list.size();++k){if(!list[k].is_number_unsigned()||!list[k].get<uint64_t>()||list[k].get<uint64_t>()>100)throw std::runtime_error("Catalog trap summon chance");
                        o.trapSummonChances[k]=uint8_t(list[k].get<uint32_t>());}
                }
                o.trapSummonDurationMs=number(s,"durationMs",0,86400000);o.trapSummonChancePct=100;
            }
            result=std::move(o);return true;
        }
        if(j.value("kind",std::string("chest"))=="decorative") { // 4.1339 a world event's decoration
            o.kind=LocalGameObjectKind::Decorative;
            o.musicScript=uint8_t(number(j,"music",0,4)); // 4.1810 a holiday music doodad (holidayMusicTick); 4.1863 3 go_bells, 4 go_brewfest_music
            o.wondervoltTrap=j.value("wondervolt",false); // 4.1814 the Winter Wondervolt trap (wondervoltTick)
            o.flamesScript=j.value("flames",false); // 4.1814 go_flames (flamesTick)
            o.heatScript=j.value("heat",false); // 4.1825 go_heat (flamesTick with Heat 7902)
            if(o.heatScript)o.flamesScript=true;
            result=std::move(o);return true;
        }
        if(j.value("kind",std::string("chest"))=="chair") { // 4.1342 a world event's chair
            o.kind=LocalGameObjectKind::Chair;o.useRadius=5;
            o.chairSlots=uint8_t(number(j,"chairSlots",1,32));o.chairHeight=uint8_t(number(j,"chairHeight",0,2));
            if(!o.chairSlots)throw std::runtime_error("Catalog quest object chair");
            result=std::move(o);return true;
        }
        if(j.value("kind",std::string("chest"))=="questgiver") {
            o.kind=LocalGameObjectKind::QuestGiver;o.useRadius=10;
            o.respawnMs=number(j,"respawnMs",0,86400000); // 3.08 an object script's despawn
            for(const auto& id:array(j,"questStarts",64))o.questStarts.push_back(uint32_t(id.get<uint64_t>()));
            for(const auto& id:array(j,"questEnds",64))o.questEnds.push_back(uint32_t(id.get<uint64_t>()));
            o.gossipMenuId=number(j,"gossipMenuId",0,UINT32_MAX); // 4.1408 a ported script's gossip object (go_wind_stone)
            if(o.questStarts.empty()&&o.questEnds.empty()&&!o.gossipMenuId)throw std::runtime_error("Catalog quest giver object");
            result=std::move(o);return true;
        }
        o.respawnMs=number(j,"respawnMs",0,86400000);o.persistent=j.value("persistent",false);o.questLootOnly=j.value("questLootOnly",false);
        o.keyItemId=number(j,"keyItem",0,UINT32_MAX); // 4.1097 its lock's key (LOCK_KEY_ITEM)
        o.chestTrapSpell=number(j,"trapSpell",0,UINT32_MAX); // 4.1118
        o.smartLoot=j.value("smartLoot",false); // 4.1717 its installed SmartGameObjectAI hears the loot
        if(j.contains("trapSummon")) { // 4.1193
            const auto& s=j.at("trapSummon");if(!s.is_object())throw std::runtime_error("Catalog quest object trap summon");
            o.trapSummonEntry=number(s,"entry",1,UINT32_MAX);o.trapSummonCount=uint8_t(number(s,"count",1,3));
                if(s.contains("entries")) { // P16 one creature per summon effect
                    const auto& list=array(s,"entries",3);if(list.size()!=o.trapSummonCount)throw std::runtime_error("Catalog trap summon entries");
                    for(size_t k=0;k<list.size();++k){if(!list[k].is_number_unsigned()||!list[k].get<uint64_t>()||list[k].get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog trap summon entry");
                        o.trapSummonEntries[k]=list[k].get<uint32_t>();}
                }
                if(s.contains("chances")) { // P16 each summon's chance
                    const auto& list=array(s,"chances",3);if(list.size()!=o.trapSummonCount)throw std::runtime_error("Catalog trap summon chances");
                    for(size_t k=0;k<list.size();++k){if(!list[k].is_number_unsigned()||!list[k].get<uint64_t>()||list[k].get<uint64_t>()>100)throw std::runtime_error("Catalog trap summon chance");
                        o.trapSummonChances[k]=uint8_t(list[k].get<uint32_t>());}
                }
            o.trapSummonDurationMs=number(s,"durationMs",0,86400000);o.trapSummonChancePct=uint8_t(number(s,"chancePct",100,100)); // 4.1195
            if(!o.trapSummonChancePct)throw std::runtime_error("Catalog quest object trap summon chance");
        }
        o.useEventId=number(j,"useEvent",0,UINT32_MAX); // 4.1164 its looted event
        if(o.chestTrapSpell&&!localChestTrapCast(o.chestTrapSpell))throw std::runtime_error("Catalog quest object trap");
        // 3.34: a herb or ore node (a herbalism / mining lock): the skill and
        // the tools the use needs, as the reviewed content's resources.
        if(j.value("kind",std::string("chest"))=="resource") {
            o.kind=LocalGameObjectKind::Resource;o.requiredSkillId=number(j,"requiredSkillId",1,65535);o.requiredSkill=number(j,"requiredSkill",0,450);
            if(j.contains("toolItemIds"))for(const auto& id:array(j,"toolItemIds",kLocalMaxGameObjectToolItems)) {
                if(!id.is_number_unsigned()||!id.get<uint64_t>()||id.get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog quest object tool");
                o.toolItemIds.push_back(id.get<uint32_t>());
            }
        } else if(j.value("kind",std::string("chest"))!="chest")throw std::runtime_error("Catalog quest object kind");
        // a row may name a reference_loot_template entry (`reference`, no item) carried in `lootRefs`.
        // a `lootId` names a table of up to kLocalMaxSharedLootRows rows in oloot.pack instead.
        Json lootSource=j;
        const uint32_t sharedId=number(j,"lootId",0,UINT32_MAX);
        if(sharedId) {
            std::vector<unsigned char> bytes; // up to kLocalMaxSharedLootRows rows: beyond a plain record's bound
            if(!impl_->hasSharedLoot||!impl_->sharedLoot.getBytes(sharedId,bytes,Impl::kSharedLootRecordBytes))throw std::runtime_error("Catalog quest object shared loot");
            lootSource=Json::parse(std::string(bytes.begin(),bytes.end()));
        }
        const size_t maxRows=sharedId?kLocalMaxSharedLootRows:kLocalMaxGameObjectLootRows;
        const auto lootRows=[&](const Json& list) {
            std::vector<LocalGameObjectLootRow> out;
            if(!list.is_array()||list.size()>maxRows)throw std::runtime_error("Catalog quest object loot rows");
            for(const auto& row:list) {
                LocalGameObjectLootRow loot;loot.reference=number(row,"reference",0,UINT32_MAX);
                loot.itemId=loot.reference?0:number(row,"itemId",1,UINT32_MAX);
                loot.chance=real(row,"chance",100,100);if(loot.chance<0)throw std::runtime_error("Catalog quest object chance");loot.group=uint8_t(number(row,"group",0,255));
                loot.minCount=uint16_t(number(row,"minCount",1,255));loot.maxCount=uint16_t(number(row,"maxCount",loot.minCount,255));
                loot.questRequired=row.value("questRequired",false);out.push_back(loot);
            }
            return out;
        };
        o.lootTable=lootRows(lootSource.contains("lootTable")?lootSource.at("lootTable"):Json::array());
        if(lootSource.contains("lootRefs")) {
            const auto& refs=lootSource.at("lootRefs");if(!refs.is_object()||refs.size()>256)throw std::runtime_error("Catalog quest object loot references");
            for(const auto& [key,list]:refs.items()) {
                const auto id=std::stoul(key);if(!id||id>UINT32_MAX||std::to_string(id)!=key)throw std::runtime_error("Catalog quest object loot reference id");
                o.lootRefs[uint32_t(id)]=lootRows(list);
            }
        }
        const bool tableOk=o.lootRefs.empty()?validLocalGameObjectLootTable(o.lootTable,maxRows):validLocalCreatureLootTable(o.lootTable,o.lootRefs,maxRows);
        const auto questRow=[&]{
            if(std::any_of(o.lootTable.begin(),o.lootTable.end(),[](const auto& r){return r.questRequired;}))return true;
            for(const auto& [id,rows]:o.lootRefs)if(std::any_of(rows.begin(),rows.end(),[](const auto& r){return r.questRequired;}))return true;
            return false;};
        if(o.lootTable.empty()||!tableOk||(o.questLootOnly&&!questRow()))
            throw std::runtime_error("Catalog quest object loot");
        result=std::move(o);return true;
    }catch(const std::exception& e){result={};error=e.what();return false;}
}
bool LocalWorldCatalog::object(uint32_t entry,LocalObjectTemplate& result,std::string& error) const {
    error.clear();result={};
    try {
        if(!impl_->loaded)throw std::runtime_error("World catalog not loaded");
        if(!impl_->hasObjects||!entry)return false;
        std::vector<unsigned char> blob;
        if(!impl_->objects.getBytes(entry,blob,4096))return false;
        GossipCursor c{blob};result.entry=entry;
        result.type=c.u32();result.displayId=c.u32();result.size=c.f32();result.flags=c.u32();result.name=c.text();
        for(auto& v:result.data)v=int32_t(c.u32());
        if(c.at!=blob.size()||result.type>35||!std::isfinite(result.size)||result.size<=0||result.size>100||result.name.size()>255)throw std::runtime_error("Catalog object record");
        return true;
    }catch(const std::exception& e){result={};error=e.what();return false;}
}
bool LocalWorldCatalog::npc(uint32_t id,LocalNpcDefinition& result,std::string& error) const {
    error.clear();try {
        if(!impl_->loaded)throw std::runtime_error("World catalog not loaded");
        Json j;if(!impl_->npcs.get(id,j))return false;LocalNpcDefinition n;
        n.id=number(j,"id",0,UINT32_MAX);if(n.id!=id)throw std::runtime_error("Catalog NPC ID mismatch");n.name=label(j,"name",96);n.displayId=number(j,"displayId",0,UINT32_MAX);n.level=uint8_t(number(j,"level",1,83));
        n.health=number(j,"health",40);n.damage=number(j,"damage",4);n.armor=number(j,"armor");n.xp=number(j,"xp");n.money=number(j,"money");n.faction=number(j,"faction",0,UINT32_MAX);n.unitFlags=number(j,"unitFlags",0,UINT32_MAX);n.requiredReputationFaction=number(j,"requiredReputationFaction",0,UINT32_MAX);n.requiredReputationRank=uint8_t(number(j,"requiredReputationRank",0,7));
        if(j.contains("gossipText"))n.gossipText=label(j,"gossipText",4096,true);
        if(j.contains("subname"))n.subname=label(j,"subname",128,true);
        n.hostile=j.value("hostile",false);n.questGiver=j.value("questGiver",false);n.trigger=j.value("trigger",false);n.critter=j.value("critter",false);n.respawnSeconds=real(j,"respawnSeconds",30,86400);n.aggroRadius=real(j,"aggroRadius",0,100);
        // creature_template.npcflag and npc_vendor, if this catalog carries
        // them. The shipped one does not, and localEffectiveNpcFlags() then
        // falls back to the transcription that ships beside the code; a catalog
        // that fills either in overrides that fallback for this creature.
        n.npcFlags=number(j,"npcFlags",0,UINT32_MAX);
        if(j.contains("killCredit")){
            const auto& credits=array(j,"killCredit",2);
            for(size_t i=0;i<credits.size();++i){
                if(!credits[i].is_number_unsigned()||!credits[i].get<uint64_t>()||credits[i].get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Invalid catalog kill credit");
                n.killCredit[i]=credits[i].get<uint32_t>();
            }
        }
        n.trainerSkill=uint16_t(number(j,"trainerSkill",0,65535));n.trainerClass=uint8_t(number(j,"trainerClass",0,11));
        // P04 creature_immunities (SchoolMask, MechanicsMask) and
        // creature_template_resistance, if this catalog carries them. A catalog
        // built previously loads with no immunity and no resistance, which is
        // the reference's own answer for a template without a set or a row.
        n.immuneSchoolMask=uint8_t(number(j,"immuneSchoolMask",0,127));
        n.immuneMechanicsMask=wide(j,"immuneMechanicsMask");
        localReadCreatureCombat(j,n);
        if(j.contains("resistances")){
            const auto& r=array(j,"resistances",6);
            if(r.size()!=6)throw std::runtime_error("Catalog resistances need six schools");
            for(size_t i=0;i<6;++i){
                if(!r[i].is_number_integer()||r[i].get<int64_t>()<0||r[i].get<uint64_t>()>65535)throw std::runtime_error("Invalid catalog resistance");
                n.resistances[i]=uint16_t(r[i].get<uint32_t>());
            }
        }
        // P05 combat reach and bounding radius, if this catalog carries them
        // (Creature.cpp:3536-3550). A catalog built previously loads with
        // zero, and localCreatureCombatReach() then answers with the
        // reference's DEFAULT_WORLD_OBJECT_SIZE for every creature.
        n.combatReach=float(real(j,"combatReach",0,1000));
        n.boundingRadius=float(real(j,"boundingRadius",0,1000));
        if(j.contains("vendor")){
            for(const auto& id:array(j,"vendor",256)){
                if(!id.is_number_integer()||id.get<int64_t>()<1||id.get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Invalid catalog vendor item");
                n.vendorItems.push_back(id.get<uint32_t>());
            }
        }
        if(!n.health||!n.level||!n.displayId||n.respawnSeconds<0||n.aggroRadius<0)throw std::runtime_error("Invalid catalog NPC values");
        for(const auto& s:array(j,"loot",kLocalMaxNpcLootStacks))n.loot.push_back(stack(s)); // 4.1569 18 ordinary + 32 quest stacks (was 16)
        // an encounter boss's rolled loot (patch_instance_catalog.py).
        if(j.contains("lootTable")) {
            const auto rows=[&](const Json& list) {
                std::vector<LocalGameObjectLootRow> out;
                if(!list.is_array()||list.size()>kLocalMaxGameObjectLootRows)throw std::runtime_error("Catalog creature loot rows");
                for(const auto& row:list) {
                    LocalGameObjectLootRow loot;loot.reference=number(row,"reference",0,UINT32_MAX);
                    loot.itemId=loot.reference?0:number(row,"itemId",1,UINT32_MAX);
                    loot.chance=real(row,"chance",100,100);loot.group=uint8_t(number(row,"group",0,255));
                    loot.minCount=uint16_t(number(row,"minCount",1,255));loot.maxCount=uint16_t(number(row,"maxCount",loot.minCount,255));
                    loot.questRequired=row.value("questRequired",false);out.push_back(loot);
                }
                return out;
            };
            n.lootTable=rows(j.at("lootTable"));
            if(j.contains("lootRefs")) {
                const auto& refs=j.at("lootRefs");if(!refs.is_object()||refs.size()>256)throw std::runtime_error("Catalog loot references");
                for(const auto& [key,list]:refs.items()) {
                    const auto id=std::stoul(key);if(!id||id>UINT32_MAX||std::to_string(id)!=key)throw std::runtime_error("Catalog loot reference id");
                    n.lootRefs[uint32_t(id)]=rows(list);
                }
            }
            if(!validLocalCreatureLootTable(n.lootTable,n.lootRefs))throw std::runtime_error("Catalog creature loot table");
        }
        result=std::move(n);return true;
    }catch(const std::exception& e){error=e.what();return false;}
}
bool LocalWorldCatalog::item(uint32_t id,LocalItemDefinition& result,std::string& error) const {
    error.clear();try {
        if(!impl_->loaded)throw std::runtime_error("World catalog not loaded");
        Json j;if(!impl_->items.get(id,j))return false;LocalItemDefinition n;n.id=number(j,"id",0,UINT32_MAX);if(n.id!=id)throw std::runtime_error("Catalog item ID mismatch");
        n.name=label(j,"name",96);n.displayId=number(j,"displayId",0,UINT32_MAX);n.stack=uint16_t(number(j,"stack",1,1000));n.slot=uint8_t(number(j,"slot",0,4));n.inventoryType=uint8_t(number(j,"inventoryType",0,255));
        n.requiredReputationFaction=number(j,"requiredReputationFaction",0,UINT32_MAX);n.requiredReputationRank=uint8_t(number(j,"requiredReputationRank",0,7));
        n.maxHealth=number(j,"maxHealth");n.attack=number(j,"attack");n.armor=number(j,"armor");n.heal=number(j,"heal");n.mana=number(j,"mana");n.value=number(j,"value");n.startQuest=number(j,"startQuest",0,UINT32_MAX);if(!n.stack)throw std::runtime_error("Zero catalog stack");
        n.maxCount=number(j,"maxCount",0,INT32_MAX-1);n.itemLimitCategory=uint16_t(number(j,"itemLimitCategory",0,65535)); // 3.68
        n.itemLevel=uint16_t(number(j,"itemLevel",0,65535));n.quality=uint8_t(number(j,"quality",0,7)); // 4.946
        n.totemCategory=uint16_t(number(j,"totemCategory",0,65535)); // 3.82
        n.sourceItemClass=j.contains("sourceItemClass")?uint8_t(number(j,"sourceItemClass",0,16)):255;
        n.sourceItemFlags=number(j,"sourceItemFlags",0,UINT32_MAX);
        n.requiredSkill=uint16_t(number(j,"requiredSkill",0,65535));n.requiredSkillRank=uint16_t(number(j,"requiredSkillRank",0,65535));
        if(j.contains("useCreate")) {
            const auto& u=j.at("useCreate");if(!u.is_object())throw std::runtime_error("Catalog item use");
            n.useCreate.spellId=number(u,"spellId",1,UINT32_MAX);n.useCreate.itemId=number(u,"itemId",1,UINT32_MAX);
            n.useCreate.count=uint16_t(number(u,"count",1,255));n.useCreate.consume=u.value("consume",false);
            n.useCreate.cooldownMs=number(u,"cooldownMs",0,86400000);
            n.useCreate.channelMs=number(u,"channelMs",0,60000); // 4.1154
            n.useCreate.areaGroupId=number(u,"areaGroupId",0,UINT32_MAX); // 4.1486
            n.useCreate.chancePct=uint8_t(number(u,"chancePct",100,100));n.useCreate.altItemId=number(u,"altItemId",0,UINT32_MAX); // 4.1520
            n.useCreate.altCount=uint16_t(number(u,"altCount",n.useCreate.altItemId?1:0,255));n.useCreate.questIncomplete=number(u,"questIncomplete",0,UINT32_MAX);
            n.useCreate.altSummonEntry=number(u,"altSummonEntry",0,UINT32_MAX);n.useCreate.altSummonMs=number(u,"altSummonMs",0,600000); // 4.1545
            if(u.contains("nearCreatures")){for(const auto& e:array(u,"nearCreatures",4)){if(!e.is_number_unsigned()||!e.get<uint64_t>()||e.get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog item near creature");n.useCreate.nearCreatures.push_back(e.get<uint32_t>());}
                n.useCreate.nearCreatureDistance=real(u,"nearCreatureDistance",1,100);n.useCreate.nearCreatureDead=u.value("nearCreatureDead",false);} // 4.1330
            for(const auto& r:array(u,"reagents",8))n.useCreate.reagents.push_back(stack(r));
            if(u.contains("focus"))for(const auto& f:array(u,"focus",256)) {
                LocalItemDefinition::UseCreateFocus place;place.mapId=number(f,"mapId",0,UINT32_MAX);
                place.x=real(f,"x");place.y=real(f,"y");place.z=real(f,"z");
                place.radius=real(f,"radius",10,50);if(place.radius<1)throw std::runtime_error("Catalog spell focus radius");place.phaseMask=number(f,"phaseMask",0,UINT32_MAX);place.objectEntry=number(f,"objectEntry",0,UINT32_MAX); /* 4.1980 */ /* 4.1462 */n.useCreate.focus.push_back(place);
            }
        }
        if(j.contains("useEvent"))parseUseEvent(j.at("useEvent"),n.useEvent); // 4.1162
        // The shipped WotLK catalog has the quest item but no use action.
        if(id==banishment::Crystal && !n.useEvent.spellId && !n.useCreate.spellId) {
            auto& use=n.useEvent;
            use.spellId=banishment::Summon;
            use.creatureEntry=banishment::Portal;
            use.creatureDurationMs=banishment::LifetimeMs;
            use.cooldownMs=banishment::CooldownMs;
            use.reagents.push_back({banishment::Shard,1});
        }
        if(j.contains("teachRecipe")) { // 3.37 recipe
            const auto& u=j.at("teachRecipe");if(!u.is_object())throw std::runtime_error("Catalog item recipe");
            auto& t=n.teachRecipe;t.spellId=number(u,"spellId",0,UINT32_MAX);if(!t.spellId)throw std::runtime_error("Catalog item recipe spell");t.learningSpellId=number(u,"learningSpellId",483,UINT32_MAX);
            t.castTimeMs=number(u,"castTimeMs",0,60000);t.interruptFlags=number(u,"interruptFlags",0,UINT32_MAX);
            t.allowableRaces=number(u,"allowableRaces",0,UINT32_MAX);t.allowableClasses=number(u,"allowableClasses",0,UINT32_MAX);
            t.requiredSkill=uint16_t(number(u,"requiredSkill",0,65535));t.requiredSkillRank=uint16_t(number(u,"requiredSkillRank",0,450));
            t.requiredLevel=uint8_t(number(u,"requiredLevel",0,80));t.team=uint8_t(number(u,"team",0,2));
            if(t.learningSpellId!=483)throw std::runtime_error("Catalog item recipe learning spell");
        }
        if(j.contains("contents")) { // 2.88 container
            // P15 a row's player conditions (LootItem::AllowedForPlayer), kept once per distinct list.
            const auto conditionsOf=[&](const Json& row)->uint32_t {
                if(!row.contains("conditions"))return 0;
                std::vector<LocalGossipCondition> list;
                for(const auto& c:array(row,"conditions",8)) {
                    LocalGossipCondition g;g.type=uint8_t(number(c,"type",1,255));g.elseGroup=uint8_t(number(c,"elseGroup",0,255));
                    g.negative=c.value("negative",false);g.value1=number(c,"value1",0,UINT32_MAX);g.value2=number(c,"value2",0,UINT32_MAX);
                    g.value3=number(c,"value3",0,UINT32_MAX);list.push_back(g);
                }
                if(list.empty())throw std::runtime_error("Catalog container conditions");
                const auto same=[&](const std::vector<LocalGossipCondition>& o){return o.size()==list.size()&&std::equal(o.begin(),o.end(),list.begin(),
                    [](const auto& a,const auto& b){return a.type==b.type&&a.elseGroup==b.elseGroup&&a.negative==b.negative&&a.value1==b.value1&&a.value2==b.value2&&a.value3==b.value3;});};
                for(size_t k=0;k<n.contentConditions.size();++k)if(same(n.contentConditions[k]))return uint32_t(k+1);
                n.contentConditions.push_back(std::move(list));return uint32_t(n.contentConditions.size());
            };
            const auto rowOf=[&](const Json& row,bool referenceAllowed) {
                LocalItemDefinition::ContentRow r;r.reference=referenceAllowed?number(row,"reference",0,UINT32_MAX):0;
                r.itemId=number(row,"itemId",r.reference?0:1,r.reference?0:UINT32_MAX);
                r.chance=real(row,"chance",100,100);if(r.chance<0)throw std::runtime_error("Catalog container chance");r.group=uint8_t(number(row,"group",0,255));
                r.minCount=uint16_t(number(row,"minCount",1,255));r.maxCount=uint16_t(number(row,"maxCount",r.minCount,255));
                r.questRequired=row.value("questRequired",false);r.condition=conditionsOf(row);return r;
            };
            const auto plainRows=[](const std::vector<LocalItemDefinition::ContentRow>& rows){std::vector<LocalGameObjectLootRow> out;
                for(const auto& r:rows)if(!r.reference)out.push_back({r.itemId,r.chance,r.group,r.minCount,r.maxCount,r.questRequired});return out;};
            for(const auto& row:array(j,"contents",kLocalMaxGameObjectLootRows))n.contents.push_back(rowOf(row,true));
            if(j.contains("contentRefs")) { // P15 the native reference tables
                const auto& refs=j.at("contentRefs");if(!refs.is_object()||refs.empty()||refs.size()>8)throw std::runtime_error("Catalog container references");
                for(const auto& [key,rows]:refs.items()) {
                    uint32_t id=0;for(const char ch:key){if(ch<'0'||ch>'9'||id>UINT32_MAX/10-9)throw std::runtime_error("Catalog container reference id");id=id*10+uint32_t(ch-'0');}
                    if(!id||!rows.is_array()||rows.empty()||rows.size()>kLocalMaxGameObjectLootRows)throw std::runtime_error("Catalog container reference");
                    std::vector<LocalItemDefinition::ContentRow> table;for(const auto& row:rows)table.push_back(rowOf(row,false));
                    if(!validLocalGameObjectLootTable(plainRows(table)))throw std::runtime_error("Catalog container reference loot");
                    n.contentRefs.emplace_back(id,std::move(table));
                }
            }
            for(const auto& r:n.contents)if(r.reference&&std::none_of(n.contentRefs.begin(),n.contentRefs.end(),[&](const auto& e){return e.first==r.reference;}))
                throw std::runtime_error("Catalog container reference missing");
            if(n.contents.empty()||!validLocalGameObjectLootTable(plainRows(n.contents)))throw std::runtime_error("Catalog container loot");
            n.lockKey=number(j,"lockKey",0,UINT32_MAX);n.lockKeyConsumed=j.value("lockKeyConsumed",false); // P15 an item-key lock
        }
        if(j.contains("useTarget")) {
            const auto& u=j.at("useTarget");if(!u.is_object())throw std::runtime_error("Catalog item target use");
            auto& t=n.useTarget;t.spellId=number(u,"spellId",1,UINT32_MAX);t.cooldownMs=number(u,"cooldownMs",0,86400000);
            t.schoolMask=uint8_t(number(u,"schoolMask",1,127));t.range=real(u,"range",5,100);if(t.range<1)throw std::runtime_error("Catalog item target range");
            t.dead=u.value("dead",false);t.consume=u.value("consume",false);
            t.eitherState=u.value("eitherState",false); // 4.1189
            t.nearby=u.value("nearby",false); // 4.1837
            t.threat=number(u,"threat",0,100000); // 4.1837
            if(u.contains("damage")) { // 4.1857
                const auto& dm=u.at("damage");if(!dm.is_object())throw std::runtime_error("Catalog item target damage");
                t.damageLow=number(dm,"low",1,1000000);t.damageHigh=number(dm,"high",t.damageLow,1000000);
            }
            if(u.contains("casterAuraByGender")) { // 4.1845
                const auto& g=array(u,"casterAuraByGender",2);
                if(g.size()!=2||!g[0].is_number_unsigned()||!g[1].is_number_unsigned()||!g[0].get<uint64_t>()||!g[1].get<uint64_t>()||
                   g[0].get<uint64_t>()>UINT32_MAX||g[1].get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog item caster aura");
                t.casterAuraMale=g[0].get<uint32_t>();t.casterAuraFemale=g[1].get<uint32_t>();
            }
            t.createItemId=number(u,"createItem",0,UINT32_MAX);t.createCount=uint8_t(number(u,"createCount",1,255));
            t.areaGroupId=number(u,"areaGroupId",0,UINT32_MAX); // 4.1355
            t.despawnTargetMs=number(u,"despawnTargetMs",0,600000); // 4.1762
            if(u.contains("hitSpells"))for(const auto& h:array(u,"hitSpells",2)){if(!h.is_number_unsigned()||!h.get<uint64_t>()||h.get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog item hit spell");t.hitSpells.push_back(h.get<uint32_t>());} // 4.1359
            if(u.contains("targetAura")) { // 4.1357
                const auto& a=u.at("targetAura");if(!a.is_object())throw std::runtime_error("Catalog item target aura");
                t.targetAura=true;t.targetAuraControl=uint8_t(number(a,"control",0,2));t.targetAuraMs=number(a,"durationMs",0,3600000);
                t.targetAuraPeriodicSpell=number(a,"periodicSpellId",0,UINT32_MAX); // 4.1358
                t.targetAuraPeriodicMs=number(a,"periodicMs",t.targetAuraPeriodicSpell?100:0,600000);
                t.targetAuraPeriodicCreateItem=number(a,"periodicCreateItem",0,UINT32_MAX);t.targetAuraPeriodicKill=a.value("periodicKill",false); // 4.1415
                t.targetAuraDamagePct=int16_t(signedNumber(a,"damagePct",0,-100,1000)); // 4.1911
                t.targetAuraDamageSchool=uint8_t(number(a,"damageSchool",t.targetAuraDamagePct?1:0,127));
                t.targetAuraHolderPct=uint8_t(number(a,"holderPct",0,100));t.targetAuraHolderMs=number(a,"holderMs",t.targetAuraHolderPct?100:0,600000);
            }
            for(const auto& r:array(u,"rules",16)) {
                LocalItemDefinition::UseTargetRule rule;rule.entry=number(r,"entry",0,UINT32_MAX);rule.aura=number(r,"aura",0,UINT32_MAX);
                rule.auraPresent=r.value("auraPresent",true);
                rule.dataId=number(r,"dataId",0,UINT32_MAX);rule.dataValue=number(r,"dataValue",0,UINT32_MAX);rule.dataPresent=r.value("dataPresent",true); // 4.1838
                t.rules.push_back(rule);
            }
            for(const auto& c:array(u,"credits",2)){if(!c.is_number_unsigned()||!c.get<uint64_t>()||c.get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog item credit");t.credits.push_back(c.get<uint32_t>());}
            if(u.contains("reagents"))for(const auto& r:array(u,"reagents",8))t.reagents.push_back(stack(r)); // 4.1305
            if(u.contains("focus"))for(const auto& f:array(u,"focus",256)) { // 4.1910 the spell focus, as useCreate's
                LocalItemDefinition::UseCreateFocus place;place.mapId=number(f,"mapId",0,UINT32_MAX);
                place.x=real(f,"x");place.y=real(f,"y");place.z=real(f,"z");
                place.radius=real(f,"radius",1,50);place.phaseMask=number(f,"phaseMask",0,UINT32_MAX);place.objectEntry=number(f,"objectEntry",0,UINT32_MAX); /* 4.1980 */t.focus.push_back(place);
            }
            if(u.contains("entryUpdates"))for(const auto& r:array(u,"entryUpdates",4)) { // 4.1329
                LocalItemDefinition::UseTargetEntryUpdate e;e.entry=number(r,"entry",1,UINT32_MAX);e.raceMask=number(r,"raceMask",0,UINT32_MAX);
                e.newEntry=number(r,"newEntry",1,UINT32_MAX);e.despawnMs=number(r,"despawnMs",0,600000);e.attack=r.value("attack",false);t.entryUpdates.push_back(e); // 4.1444 attack
            }
        }
        result=std::move(n);return true;
    }catch(const std::exception& e){error=e.what();return false;}
}
bool LocalWorldCatalog::quest(uint32_t id,LocalQuestDefinition& result,std::string& error) const {
    error.clear();try {
        if(!impl_->loaded)throw std::runtime_error("World catalog not loaded");
        Json j;if(!impl_->quests.get(id,j))return false;LocalQuestDefinition q;q.id=number(j,"id",0,UINT32_MAX);if(q.id!=id)throw std::runtime_error("Catalog quest ID mismatch");
        q.title=label(j,"title",96);q.description=label(j,"description",1024,true);
        for(const auto& [key,field]:{std::pair<const char*,std::string*>{"details",&q.details},{"objectivesText",&q.objectivesText},{"progressText",&q.progressText},{"rewardText",&q.rewardText}})
            if(j.contains(key))*field=label(j,key,4000); // 4.1327
q.giverEntry=number(j,"giverEntry",0,UINT32_MAX);q.turnInEntry=number(j,"turnInEntry",0,UINT32_MAX);q.prerequisite=number(j,"prerequisite",0,UINT32_MAX);q.minLevel=uint8_t(number(j,"minLevel",1,80));
        q.allowableRaces=number(j,"allowableRaces",0,UINT32_MAX);q.allowableClasses=number(j,"allowableClasses",0,UINT32_MAX);q.requiredSkill=number(j,"requiredSkill",0,UINT32_MAX);q.requiredSkillValue=uint16_t(number(j,"requiredSkillValue",0,450));
        if(j.contains("rewardLearnSpells"))for(const auto& id:array(j,"rewardLearnSpells",3)){if(!id.is_number_unsigned()||!id.get<uint64_t>()||id.get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog reward spell");q.rewardLearnSpells.push_back(id.get<uint32_t>());}
        q.rewardCastSpell=number(j,"rewardCastSpell",0,UINT32_MAX); // 4.1069
        q.rewardRidingSkill=uint16_t(number(j,"rewardRidingSkill",0,300)); // 4.1211
        if(q.rewardRidingSkill%75)throw std::runtime_error("Catalog quest riding skill");
        q.sourceTaxiPath=number(j,"sourceTaxiPath",0,UINT32_MAX); // 4.1204
        q.sourceSelfAura=number(j,"sourceSelfAura",0,UINT32_MAX); // 4.1332
        if(j.contains("sourceBrewfestRam")){if(!j.at("sourceBrewfestRam").is_boolean())throw std::runtime_error("Catalog quest Brewfest ram");q.sourceBrewfestRam=j.at("sourceBrewfestRam").get<bool>();} // 4.1549
        q.sourceComplete=number(j,"sourceComplete",0,UINT32_MAX); // 4.1410
        if(j.contains("sourceItems"))for(const auto& s:array(j,"sourceItems",3)){ // 4.1429
            if(!s.is_object())throw std::runtime_error("Catalog source item");
            q.sourceItems.push_back({number(s,"itemId",1,UINT32_MAX),uint16_t(number(s,"count",1,20))});}
        if(j.contains("sourceLearnSpells"))for(const auto& id:array(j,"sourceLearnSpells",3)){
            if(!id.is_number_unsigned()||!id.get<uint64_t>()||id.get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog source spell");
            q.sourceLearnSpells.push_back(id.get<uint32_t>());}
        if(j.contains("rewardBind")){ // 4.1400
            const auto& t=j.at("rewardBind");if(!t.is_object())throw std::runtime_error("Catalog reward bind");q.rewardBind=true;
            q.rewardBindMap=number(t,"mapId",0,65535);q.rewardBindX=real(t,"x");q.rewardBindY=real(t,"y");q.rewardBindZ=real(t,"z");
            q.rewardBindO=real(t,"orientation",0,100);}
        if(j.contains("rewardTeleport")){ // 4.1400
            const auto& t=j.at("rewardTeleport");if(!t.is_object())throw std::runtime_error("Catalog reward teleport");q.rewardTeleport=true;
            q.rewardTeleportMap=number(t,"mapId",0,65535);q.rewardTeleportX=real(t,"x");q.rewardTeleportY=real(t,"y");q.rewardTeleportZ=real(t,"z");
            q.rewardTeleportO=real(t,"orientation",0,100);}
        if(j.contains("sourceTeleport")){ // 4.1384
            const auto& t=j.at("sourceTeleport");if(!t.is_object())throw std::runtime_error("Catalog source teleport");
            q.sourceTeleportMap=number(t,"mapId",0,65535);q.sourceTeleportX=real(t,"x");q.sourceTeleportY=real(t,"y");q.sourceTeleportZ=real(t,"z");
            q.sourceTeleportO=real(t,"orientation",0,100);q.sourceTeleportDelayMs=number(t,"delayMs",1,60000);}
        if(j.contains("sourceSummon")){ // 4.1206
            const auto& summon=j.at("sourceSummon");if(!summon.is_object())throw std::runtime_error("Catalog source summon");
            q.sourceSummonEntry=number(summon,"entry",0,UINT32_MAX);q.sourceSummonDurationMs=number(summon,"durationMs",0,86400000);}
        if(j.contains("sourceVehicleSummon")){ // 4.1744
            const auto& v=j.at("sourceVehicleSummon");if(!v.is_object())throw std::runtime_error("Catalog source vehicle summon");
            q.sourceVehicleEntry=number(v,"entry",1,UINT32_MAX);q.sourceVehicleMap=number(v,"mapId",0,65535);
            q.sourceVehicleX=real(v,"x");q.sourceVehicleY=real(v,"y");q.sourceVehicleZ=real(v,"z");q.sourceVehicleO=real(v,"orientation",0,100);
            q.sourceVehicleDurationMs=number(v,"durationMs",0,86400000);}
        if(j.contains("sourceCompanion")){ // P15
            const auto& v=j.at("sourceCompanion");if(!v.is_object())throw std::runtime_error("Catalog source companion");
            q.sourceCompanionEntry=number(v,"entry",1,UINT32_MAX);q.sourceCompanionMap=number(v,"mapId",0,65535);
            q.sourceCompanionX=real(v,"x");q.sourceCompanionY=real(v,"y");q.sourceCompanionZ=real(v,"z");q.sourceCompanionO=real(v,"orientation",0,100);
            q.sourceCompanionDurationMs=number(v,"durationMs",0,86400000);}
        q.rewardSpecialization=number(j,"rewardSpecialization",0,UINT32_MAX); // 4.1120
        if(j.contains("rewardUnlearnSpecializations"))for(const auto& id:array(j,"rewardUnlearnSpecializations",3)){
            if(!id.is_number_unsigned()||!id.get<uint64_t>()||id.get<uint64_t>()>UINT32_MAX||!q.rewardSpecialization)throw std::runtime_error("Catalog reward unlearn");
            q.rewardUnlearnSpecializations.push_back(id.get<uint32_t>());}
        // 3.31 [kind, value, races, classes, minLevel, maxLevel] of the reward spell's effects.
        if(j.contains("rewardSpellEffects"))for(const auto& e:array(j,"rewardSpellEffects",6)) {
            if(!e.is_array()||e.size()!=6)throw std::runtime_error("Catalog reward spell effect");
            for(const auto& f:e)if(!f.is_number_unsigned()||f.get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog reward spell effect");
            LocalQuestRewardEffect r;r.kind=uint8_t(e[0].get<uint64_t>());r.value=e[1].get<uint32_t>();r.races=e[2].get<uint32_t>();r.classes=e[3].get<uint32_t>();
            if(r.kind<kLocalQuestRewardComplete||r.kind>kLocalQuestRewardCompleteCatalog||!r.value||e[4].get<uint64_t>()>80||e[5].get<uint64_t>()>80)throw std::runtime_error("Catalog reward spell effect");
            r.minLevel=uint8_t(e[4].get<uint64_t>());r.maxLevel=uint8_t(e[5].get<uint64_t>());q.rewardSpellEffects.push_back(r);
        }
        q.requiredMinRepFaction=number(j,"requiredMinRepFaction",0,UINT32_MAX);q.requiredMaxRepFaction=number(j,"requiredMaxRepFaction",0,UINT32_MAX);q.requiredMinRepValue=signedNumber(j,"requiredMinRepValue");q.requiredMaxRepValue=signedNumber(j,"requiredMaxRepValue");
        if(j.contains("reputationRequirements")){size_t ri=0;for(const auto& r:array(j,"reputationRequirements",2)){q.requiredReputationFactions[ri]=number(r,"factionId",1,UINT32_MAX);q.requiredReputationValues[ri]=signedNumber(r,"value",0,-42000,42999);++ri;}}
        q.xp=number(j,"xp");q.money=number(j,"money");q.rewardItem=number(j,"rewardItem",0,UINT32_MAX);q.rewardCount=uint16_t(number(j,"rewardCount",0,65535));
        if(j.contains("additionalRewards"))for(const auto& r:array(j,"additionalRewards",3))q.additionalRewards.push_back(stack(r));
        if(j.contains("rewardChoices"))for(const auto& r:array(j,"rewardChoices",6))q.rewardChoices.push_back(stack(r));
        if(j.contains("reputationRewards"))for(const auto& r:array(j,"reputationRewards",5)){LocalQuestReputationReward rr;rr.factionId=number(r,"factionId",0,UINT32_MAX);rr.valueId=signedNumber(r,"valueId",0,-9,9);rr.overrideValue=signedNumber(r,"overrideValue",0,-4200000,4200000);q.reputationRewards.push_back(rr);}
        if(!validLocalQuestRewards(q))throw std::runtime_error("Invalid catalog quest reward bundle");
        // 2.69: the quest source item and the reward-time item drops.
        if(j.contains("startItem")){const auto& si=j.at("startItem");q.startItem=stack(si);q.startItemKeep=si.value("keep",false);}
        if(j.contains("itemDrops"))for(const auto& r:array(j,"itemDrops",4))q.itemDrops.push_back(stack(r));
        // 2.70: an item-started quest, a repeatable quest, a money payment.
        if(j.contains("starterItem")){const auto& si=j.at("starterItem");q.starterItemId=number(si,"itemId",1,UINT32_MAX);q.starterItemKeep=si.value("keep",false);}
        q.repeatable=j.value("repeatable",false);q.moneyCost=number(j,"moneyCost",0,1000000000);
        if(j.contains("reset")) {
            const auto reset=j.at("reset").is_string()?j.at("reset").get<std::string>():std::string{};
            q.resetKind=reset=="daily"?1:reset=="weekly"?2:reset=="monthly"?3:0; // 4.1726 monthly
            if(!q.resetKind||!q.repeatable)throw std::runtime_error("Catalog quest reset period");
        }
        if(j.contains("rewardMail")) { // 2.87 reward letter
            const auto& m=j.at("rewardMail");q.rewardMail.templateId=number(m,"template",1,UINT32_MAX);
            q.rewardMail.delaySeconds=number(m,"delaySeconds",0,UINT32_MAX);
            q.rewardMail.subject=label(m,"subject",64,true);q.rewardMail.body=label(m,"body",1024,true);
            for(const auto& r:array(m,"items",12))q.rewardMail.items.push_back(stack(r));
        }
        if(j.contains("pool")) { // 2.87 quest pool
            const auto& pool=j.at("pool");q.poolId=number(pool,"id",1,UINT32_MAX);q.poolMax=uint8_t(number(pool,"max",1,32));
            for(const auto& m:array(pool,"members",32)){if(!m.is_number_unsigned()||!m.get<uint64_t>()||m.get<uint64_t>()>UINT32_MAX)throw std::runtime_error("Catalog quest pool member");q.poolMembers.push_back(m.get<uint32_t>());}
            if(std::find(q.poolMembers.begin(),q.poolMembers.end(),q.id)==q.poolMembers.end()||q.poolMembers.size()<=q.poolMax)throw std::runtime_error("Catalog quest pool");
        }
        q.giverObject=number(j,"giverObject",0,UINT32_MAX);q.turnInObject=number(j,"turnInObject",0,UINT32_MAX);
        q.giverEvent=number(j,"giverEvent",0,65535); // 3.32
        q.noRepSpillover=j.value("noRepSpillover",false); // 3.35
        if(j.contains("exploreTriggers"))for(const auto& t:array(j,"exploreTriggers",4)) {
            LocalQuestDefinition::ExploreTrigger e;e.mapId=number(t,"mapId",0,65535);e.x=real(t,"x");e.y=real(t,"y");e.z=real(t,"z");
            e.radius=real(t,"radius",0,1000);e.boxX=real(t,"boxX",0,1000);e.boxY=real(t,"boxY",0,1000);e.boxZ=real(t,"boxZ",0,1000);e.boxO=real(t,"boxO",0,100);
            if(!(e.radius>0)&&!(e.boxX>0&&e.boxY>0&&e.boxZ>0))throw std::runtime_error("Catalog explore trigger");
            q.exploreTriggers.push_back(e);
        }
        for(const auto& o:array(j,"objectives",kLocalMaxQuestObjectives)){LocalQuestObjective d;const auto t=label(o,"type",16);if(t=="kill")d.type=LocalQuestObjective::Type::Kill;else if(t=="collect")d.type=LocalQuestObjective::Type::Collect;else if(t=="talk")d.type=LocalQuestObjective::Type::Talk;else if(t=="event")d.type=LocalQuestObjective::Type::Event;else if(t=="object")d.type=LocalQuestObjective::Type::Object;else if(t=="pvp")d.type=LocalQuestObjective::Type::Pvp;else throw std::runtime_error("Unsupported catalog objective");if(d.type==LocalQuestObjective::Type::Object||d.type==LocalQuestObjective::Type::Pvp)d.text=label(o,"text",128);d.entry=number(o,"entry",0,UINT32_MAX);if(d.type==LocalQuestObjective::Type::Event){d.text=label(o,"text",128);if(d.entry||number(o,"count",1,1)!=1)throw std::runtime_error("Invalid catalog event objective");d.count=1;q.objectives.push_back(d);continue;}d.count=uint16_t(number(o,"count",1,65535));if(!d.entry||!d.count)throw std::runtime_error("Zero catalog objective");q.objectives.push_back(d);}
        if(int(bool(q.giverEntry))+int(bool(q.starterItemId))+int(bool(q.giverObject))!=1||bool(q.turnInEntry)==bool(q.turnInObject)||
           !q.minLevel||(q.objectives.empty()&&!q.turnInObject)||(q.giverEvent&&q.starterItemId))throw std::runtime_error("Incomplete catalog quest");
        result=std::move(q);return true;
    }catch(const std::exception& e){error=e.what();return false;}
}
bool LocalWorldCatalog::questContacts(uint32_t id,std::vector<LocalQuestDefinition>& result,std::string& error) const {
    result.clear();error.clear();try{
        if(!impl_->loaded)throw std::runtime_error("World catalog not loaded");
        Json j;if(!impl_->contacts.get(id,j))return true;
        if(!j.is_array()||j.size()>512)throw std::runtime_error("Catalog quest contact bound");
        for(const auto& qid:j){if(!qid.is_number_unsigned()&&!qid.is_number_integer())throw std::runtime_error("Invalid catalog contact ID");const auto idValue=qid.get<int64_t>();if(idValue<1||uint64_t(idValue)>UINT32_MAX)throw std::runtime_error("Invalid catalog contact ID");LocalQuestDefinition q;if(!quest(uint32_t(idValue),q,error))throw std::runtime_error(error.empty()?"Missing catalog contact quest":error);result.push_back(std::move(q));}return true;
    }catch(const std::exception& e){result.clear();error=e.what();return false;}
}
bool LocalWorldCatalog::questsForNpc(uint32_t entry,std::vector<LocalQuestDefinition>& result,std::string& error) const {
    result.clear();error.clear();
    if(!entry||entry>=0x80000000u){error="Invalid NPC quest contact entry";return false;}
    if(!questContacts(entry,result,error))return false;
    for(const auto& q:result)if(q.giverEntry!=entry&&q.turnInEntry!=entry){
        result.clear();error="Mismatched NPC quest contact";return false;
    }
    return true;
}
bool LocalWorldCatalog::questsForObject(uint32_t entry,std::vector<LocalQuestDefinition>& result,std::string& error) const {
    result.clear();error.clear();
    if(!entry||entry>=0x80000000u){error="Invalid object quest contact entry";return false;}
    // contacts.pack reserves bit 31 for GameObject template relations, not spawn IDs.
    if(!questContacts(entry|0x80000000u,result,error))return false;
    for(const auto& q:result)if(q.giverObject!=entry&&q.turnInObject!=entry){
        result.clear();error="Mismatched object quest contact";return false;
    }
    return true;
}
uint32_t LocalWorldCatalog::fingerprint()const{return impl_->fingerprint;}
const std::vector<LocalCatalogStart>& LocalWorldCatalog::starts()const{return impl_->starts;}
const std::vector<LocalCatalogMap>& LocalWorldCatalog::maps()const{return impl_->maps;}
const std::vector<LocalCatalogDestination>& LocalWorldCatalog::destinations()const{return impl_->destinations;}
size_t LocalWorldCatalog::lastQueryRecordsRead()const{return impl_->lastRead;}
LocalCatalogIoStats LocalWorldCatalog::ioStats() const {
    LocalCatalogIoStats result;
    for (const File* f : {static_cast<const File*>(&impl_->cells), static_cast<const File*>(&impl_->spawns),
         static_cast<const File*>(&impl_->npcs), static_cast<const File*>(&impl_->items),
         static_cast<const File*>(&impl_->quests), static_cast<const File*>(&impl_->contacts)}) {
        result.diskReads += f->diskReads; result.cacheHits += f->cacheHits;
        result.cacheBytes += f->pages.size()*sizeof(File::Page);
    }
    return result;
}

}
