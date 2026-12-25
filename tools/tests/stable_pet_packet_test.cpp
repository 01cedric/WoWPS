#include "game/world_packets.hpp"
#include "game/opcodes.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
int main(int argc,char** argv) {
    assert(argc==2);OpcodeTable table;assert(table.loadFromJson(argv[1]));setActiveOpcodeTable(&table);
    for(uint64_t guid:{0xF130000000000001ULL,0x0123456789ABCDEFULL}) {
        for(unsigned slot=0;slot<=255;++slot) {
            auto stable=StablePetPacket::build(guid,uint8_t(slot));
            assert(stable.getOpcode()==0x270&&stable.getSize()==8);
            assert(stable.readUInt64()==guid&&stable.getRemainingSize()==0);
        }
        auto list=ListStabledPetsPacket::build(guid);
        assert(list.getOpcode()==0x26f&&list.getSize()==8&&list.readUInt64()==guid&&list.getRemainingSize()==0);
        auto unstable=UnstablePetPacket::build(guid,0x12345678);
        assert(unstable.getOpcode()==0x271&&unstable.getSize()==12&&unstable.readUInt64()==guid&&
            unstable.readUInt32()==0x12345678&&unstable.getRemainingSize()==0);
    }
    setActiveOpcodeTable(nullptr);
    std::cout<<"PASS actual WotLK StablePetPacket builder: only GUID for all presentation slots, real opcode table and Packet byte order; list/unstable retained\n";
}
