#include "game/local_world_catalog.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
#include <set>
using namespace wowee::game;
static uint32_t read32(std::istream& input) {
    unsigned char b[4];input.read(reinterpret_cast<char*>(b),4);assert(input);
    return uint32_t(b[0])|(uint32_t(b[1])<<8)|(uint32_t(b[2])<<16)|(uint32_t(b[3])<<24);
}
int main(int argc,char** argv) {
    assert(argc==2);const std::string directory=argv[1];std::string error;
    LocalWorldCatalog catalog;assert(catalog.load(directory,error));
    std::ifstream input(directory+"/contacts.pack",std::ios::binary);assert(input);
    input.seekg(8);const auto count=read32(input);assert(read32(input)==16);
    std::set<uint32_t> entries,npcEntries;
    for(uint32_t i=0;i<count;++i){const auto key=read32(input);input.seekg(12,std::ios::cur);if(key&0x80000000u)entries.insert(key&0x7fffffffu);else npcEntries.insert(key);}
    assert(!entries.empty());size_t relations=0;
    for(const auto entry:entries) {
        std::vector<LocalQuestDefinition> quests;
        assert(catalog.questsForObject(entry,quests,error)&&error.empty()&&!quests.empty());
        std::set<uint32_t> ids;
        for(const auto& q:quests){assert(q.giverObject==entry||q.turnInObject==entry);assert(ids.insert(q.id).second);++relations;}
        std::vector<LocalQuestDefinition> repeat;assert(catalog.questsForObject(entry,repeat,error));assert(repeat.size()==quests.size());
    }
    std::vector<LocalQuestDefinition> rejected;
    for(const auto entry:npcEntries){
        std::vector<LocalQuestDefinition> quests;assert(catalog.questsForNpc(entry,quests,error));
        for(const auto& q:quests)assert(q.giverEntry==entry||q.turnInEntry==entry);
    }
    assert(!catalog.questsForNpc(0x8000002au,rejected,error)&&rejected.empty());
    assert(!catalog.questsForObject(0,rejected,error)&&rejected.empty()&&!error.empty());
    assert(!catalog.questsForObject(0x80000000u,rejected,error)&&rejected.empty());
    std::cout<<"PASS real catalog object contacts: entries="<<entries.size()<<" relations="<<relations<<" NPC entries="<<npcEntries.size()<<"\n";
}
