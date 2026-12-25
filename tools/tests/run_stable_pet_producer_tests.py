#!/usr/bin/env python3
"""Actual SpellHandler stable producer body; owner/socket facades, not live server proof."""
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'src/game/spell_handler.cpp').read_text()
matches = list(re.finditer(r'^void SpellHandler::stablePet\(uint8_t slot\) \{[\s\S]*?^\}', source, re.M))
if len(matches) != 1:
    raise SystemExit('missing/ambiguous actual stable producer')
dispatch_source = (root / 'src/game/game_handler_packets.cpp').read_text()
result_matches = list(re.finditer(
    r'dispatchTable_\[Opcode::SMSG_STABLE_RESULT\] = \[this\]\(network::Packet& packet\) \{([\s\S]*?)^    \};',
    dispatch_source, re.M))
if len(result_matches) != 1:
    raise SystemExit('missing/ambiguous actual stable result consumer')
prefix = r'''
#include "game/world_packets.hpp"
#include "game/notice_packets.hpp"
#include "game/opcodes.hpp"
#include <cassert>
#include <iostream>
#include <vector>
#define LOG_INFO(...) ((void)0)
using namespace wowee::game;
enum class WorldState { IN_WORLD, LOADING };
struct Socket { std::vector<wowee::network::Packet> packets;
    void send(const wowee::network::Packet& p) { packets.push_back(p); } };
struct Owner {
    WorldState state=WorldState::IN_WORLD; Socket socket; bool connected=true;
    uint64_t master=123, pet=0; unsigned errors=0;
    WorldState getState() { return state; }
    Socket* getSocket() { return connected ? &socket : nullptr; }
    uint64_t& stableMasterGuidRef() { return master; }
    uint64_t& petGuidRef() { return pet; }
    void raiseUiError(const char*) { ++errors; }
};
struct SpellHandler { Owner& owner_; void stablePet(uint8_t); };
'''
result_consumer = r'''
struct StableResultConsumer {
    bool stableWindowOpen_=true; uint64_t stableMasterGuid_=123;
    Socket capture; Socket* socket=&capture;
    std::vector<std::string> errors,messages;
    void addUIError(const char* message) { errors.emplace_back(message); }
    void addSystemChatMessage(const char* message) { messages.emplace_back(message); }
    void handle(wowee::network::Packet& packet) {
''' + result_matches[0].group(1) + '\n    }\n};\n'
suffix = r'''
int main(int argc,char** argv) {
    assert(argc==2); OpcodeTable table; assert(table.loadFromJson(argv[1])); setActiveOpcodeTable(&table);
    for(uint64_t pet : {uint64_t(0),uint64_t(999)}) {
        Owner owner; owner.pet=pet; SpellHandler handler{owner};
        for(unsigned slot=0;slot<256;++slot) handler.stablePet(uint8_t(slot));
        assert(owner.errors==0 && owner.socket.packets.size()==256);
        for(auto packet : owner.socket.packets) {
            assert(packet.getOpcode()==0x270 && packet.getSize()==8);
            assert(packet.readUInt64()==123 && packet.getRemainingSize()==0);
        }
    }
    for(unsigned guard=0;guard<3;++guard) {
        Owner owner; if(guard==0)owner.state=WorldState::LOADING;
        if(guard==1)owner.connected=false; if(guard==2)owner.master=0;
        SpellHandler{owner}.stablePet(1); assert(owner.socket.packets.empty() && owner.errors==0);
    }
    for(unsigned result=0;result<256;++result) {
        StableResultConsumer consumer;
        wowee::network::Packet packet(0); packet.writeUInt8(uint8_t(result));
        consumer.handle(packet);
        const bool success=result==8 || result==9 || result==10;
        const bool error=result==1 || result==6 || result==12;
        const char* expected=nullptr;
        switch(result) {
            case 1: expected="Stable failed: not enough money."; break;
            case 6: expected="Stable failed: pet cannot be stabled or retrieved."; break;
            case 8: expected="Pet stored in stable."; break;
            case 9: expected="Pet retrieved from stable."; break;
            case 10: expected="Stable slot purchased."; break;
            case 12: expected="Stable failed: you cannot control exotic pets."; break;
        }
        assert(consumer.errors.size()==unsigned(error));
        assert(consumer.messages.size()==unsigned(success || error));
        if(expected)assert(consumer.messages.front()==expected);
        if(error)assert(consumer.errors.front()==expected);
        assert(consumer.capture.packets.size()==unsigned(success));
        if(success) {
            auto refresh=consumer.capture.packets.front();
            assert(refresh.getOpcode()==0x26f && refresh.getSize()==8 && refresh.readUInt64()==123);
        }
    }
    for(unsigned guard=0;guard<4;++guard) {
        StableResultConsumer consumer; wowee::network::Packet packet(0);
        if(guard!=3)packet.writeUInt8(9);
        if(guard==0)consumer.stableWindowOpen_=false;
        if(guard==1)consumer.stableMasterGuid_=0;
        if(guard==2)consumer.socket=nullptr;
        consumer.handle(packet); assert(consumer.capture.packets.empty());
    }
    setActiveOpcodeTable(nullptr);
    std::cout << "PASS actual SpellHandler stable producer: with/without active ActorGUID, all presentation slots, world/socket/master guards; owner/socket facades, no live server proof\n";
    std::cout << "PASS actual SMSG_STABLE_RESULT consumer: all 256 codes, exact success/error messages and refresh only for 8/9/10; closed/master/socket/truncation guards; facade integration only\n";
}
'''
with tempfile.TemporaryDirectory(prefix='wowps-stable-producer-') as directory:
    temp = Path(directory)
    unit = temp / 'producer.cpp'
    unit.write_text(prefix + matches[0].group() + result_consumer + suffix)
    flags = ['-fsanitize=address,undefined', '-fno-omit-frame-pointer'] if os.getenv('SANITIZE') == '1' else []
    executable = temp / 'test'
    subprocess.run([os.getenv('CXX', 'c++'), '-std=c++20', '-O0', '-g1',
                    '-ffunction-sections', '-fdata-sections', *flags, *shlex.split(os.getenv('CXXFLAGS', '')),
                    '-I'+str(root/'include'), '-I'+str(root/'extern'), '-I'+str(root/'extern/glm'),
                    str(unit), str(root/'src/game/world_packets_economy.cpp'), str(root/'src/game/notice_packets.cpp'),
                    str(root/'src/network/packet.cpp'), str(root/'src/game/opcode_table.cpp'),
                    str(root/'src/core/logger.cpp'), '-Wl,--gc-sections', '-pthread', '-lz',
                    '-o', str(executable)], check=True)
    env = dict(os.environ)
    env.setdefault('ASAN_OPTIONS', 'detect_leaks=0')
    env.setdefault('UBSAN_OPTIONS', 'halt_on_error=1')
    subprocess.run([str(executable), str(root/'Data/expansions/wotlk/opcodes.json')], check=True, env=env)
