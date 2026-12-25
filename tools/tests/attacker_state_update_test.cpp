// 4.1547 SMSG_ATTACKERSTATEUPDATE in the layout AzerothCore 4e80596 writes
// (Unit::SendAttackStateUpdate): 12-byte sub-damages, absorb and resist
// arrays only under their hit flags, a uint8 TargetState.
#include "game/world_packets.hpp"
#include "network/packet.hpp"
#include <cassert>
#include <cstdio>

using namespace wowee;

namespace {
network::Packet swing(uint32_t hitInfo, uint8_t targetState, uint32_t damage, uint32_t absorb, uint32_t resist,
                      uint32_t blocked) {
    network::Packet p(0x14A);
    p.writeUInt32(hitInfo);
    p.writePackedGuid(0xF130000000001234ull);
    p.writePackedGuid(0x0000000000000042ull);
    p.writeUInt32(damage);
    p.writeUInt32(0);   // overkill
    p.writeUInt8(1);    // count
    p.writeUInt32(1);   // physical
    p.writeFloat(float(damage));
    p.writeUInt32(damage);
    if (hitInfo & (0x20 | 0x40)) p.writeUInt32(absorb);
    if (hitInfo & (0x80 | 0x100)) p.writeUInt32(resist);
    p.writeUInt8(targetState);
    p.writeUInt32(0);
    p.writeUInt32(0);
    if (hitInfo & 0x2000) p.writeUInt32(blocked);
    if (hitInfo & 0x800000) p.writeUInt32(0);
    return p;
}
} // namespace

int main() {
    game::AttackerStateUpdateData d;
    // A plain hit: VICTIMSTATE_HIT (1), nothing absorbed.
    auto p = swing(0x2, 1, 57, 0, 0, 0);
    p.setReadPos(0);
    assert(game::AttackerStateUpdateParser::parse(p, d));
    assert(d.attackerGuid == 0xF130000000001234ull && d.targetGuid == 0x42);
    assert(d.totalDamage == 57 && d.subDamages.size() == 1 && d.subDamages[0].intDamage == 57);
    assert(d.victimState == 1 && d.subDamages[0].absorbed == 0 && d.subDamages[0].resisted == 0 && d.blocked == 0);
    assert(p.getRemainingSize() == 0);

    // Dodge (2), and a crit with a partial absorb, a partial resist, a block and rage.
    d = {};
    p = swing(0x2, 2, 0, 0, 0, 0);
    p.setReadPos(0);
    assert(game::AttackerStateUpdateParser::parse(p, d) && d.victimState == 2);
    d = {};
    p = swing(0x2 | 0x40 | 0x100 | 0x200 | 0x2000 | 0x800000, 1, 90, 11, 7, 23);
    p.setReadPos(0);
    assert(game::AttackerStateUpdateParser::parse(p, d));
    assert(d.isCrit() && d.subDamages[0].absorbed == 11 && d.subDamages[0].resisted == 7 && d.blocked == 23);
    assert(d.victimState == 1 && p.getRemainingSize() == 0);

    // Glancing (0x10000) and crushing (0x20000) normalise to the bits the struct tests.
    d = {};
    p = swing(0x2 | 0x10000, 1, 30, 0, 0, 0);
    p.setReadPos(0);
    assert(game::AttackerStateUpdateParser::parse(p, d) && d.isGlancing() && !d.isCrushing());
    d = {};
    p = swing(0x2 | 0x20000, 1, 300, 0, 0, 0);
    p.setReadPos(0);
    assert(game::AttackerStateUpdateParser::parse(p, d) && d.isCrushing() && !d.isGlancing());

    // A truncated packet rewinds and answers false.
    p = swing(0x2, 1, 57, 0, 0, 0);
    std::vector<uint8_t> cut(p.getData().begin(), p.getData().end() - 5);
    network::Packet shortPacket(0x14A, cut);
    d = {};
    assert(!game::AttackerStateUpdateParser::parse(shortPacket, d) && shortPacket.getReadPos() == 0);
    std::puts("attacker_state_update_test: ok");
    return 0;
}
