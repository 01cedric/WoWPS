#include "game/warden_packets.hpp"

#include "game/opcode_table.hpp"
#include "game/opcodes.hpp"
#include "game/warden_constants.hpp"
#include "network/packet.hpp"
#include "auth/crypto.hpp"

#include <algorithm>

namespace wowee {
namespace game {

bool parseWardenModuleUse(const std::vector<uint8_t>& plain, WardenModuleUseData& out) {
    if (plain.size() < 37 || plain[0] != WARDEN_SMSG_MODULE_USE) return false;
    std::copy(plain.begin() + 1, plain.begin() + 17, out.moduleId.begin());
    std::copy(plain.begin() + 17, plain.begin() + 33, out.moduleKey.begin());
    out.size = static_cast<uint32_t>(plain[33]) | (static_cast<uint32_t>(plain[34]) << 8) |
               (static_cast<uint32_t>(plain[35]) << 16) | (static_cast<uint32_t>(plain[36]) << 24);
    return true;
}

bool parseWardenModuleCache(const std::vector<uint8_t>& plain, std::vector<uint8_t>& chunk) {
    if (plain.size() < 3 || plain[0] != WARDEN_SMSG_MODULE_CACHE) return false;
    const size_t size = static_cast<size_t>(plain[1]) | (static_cast<size_t>(plain[2]) << 8);
    if (plain.size() < 3 + size) return false;
    chunk.insert(chunk.end(), plain.begin() + 3, plain.begin() + 3 + static_cast<std::ptrdiff_t>(size));
    return true;
}

bool parseWardenHashRequest(const std::vector<uint8_t>& plain, std::array<uint8_t, 16>& seed) {
    if (plain.size() < 17 || plain[0] != WARDEN_SMSG_HASH_REQUEST) return false;
    std::copy(plain.begin() + 1, plain.begin() + 17, seed.begin());
    return true;
}

std::vector<uint8_t> wardenModuleMissing() { return {WARDEN_CMSG_MODULE_MISSING}; }
std::vector<uint8_t> wardenModuleOk() { return {WARDEN_CMSG_MODULE_OK}; }

std::vector<uint8_t> wardenHashResult(const uint8_t reply[20]) {
    std::vector<uint8_t> out{WARDEN_CMSG_HASH_RESULT};
    out.insert(out.end(), reply, reply + 20);
    return out;
}

WardenCheckOpcodes acWardenCheckOpcodes() { return {0xF3, 0xD9, 0xB2, 0xBF, 0x98, 139, 0x7E, 0x71, 0x57}; }

WardenCheckKind decodeWardenCheck(uint8_t raw, uint8_t xorByte, const WardenCheckOpcodes& op) {
    const uint8_t d = raw ^ xorByte;
    static constexpr WardenCheckKind order[9] = {
        WardenCheckKind::Mem, WardenCheckKind::Module, WardenCheckKind::PageA, WardenCheckKind::PageB,
        WardenCheckKind::Mpq, WardenCheckKind::Lua, WardenCheckKind::Proc, WardenCheckKind::Driver,
        WardenCheckKind::Timing};
    for (size_t i = 0; i < 9; ++i) if (d == op[i]) return order[i];
    return WardenCheckKind::Unknown;
}

bool parseWardenCheatChecksHeader(const std::vector<uint8_t>& plain, WardenCheatChecksRequest& out) {
    out = {};
    if (plain.size() < 3 || plain[0] != WARDEN_SMSG_CHEAT_CHECKS_REQUEST) return false;
    size_t pos = 1;
    while (pos < plain.size()) {
        const uint8_t len = plain[pos++];
        if (len == 0) break;
        if (pos + len > plain.size()) return false;
        out.strings.emplace_back(reinterpret_cast<const char*>(plain.data() + pos), len);
        pos += len;
    }
    out.checksBegin = pos;
    out.xorByte = plain.back();
    return pos < plain.size();
}

bool parseWardenCheatChecksRequest(const std::vector<uint8_t>& plain, const WardenCheckOpcodes& opcodes,
                                   WardenCheatChecksRequest& out) {
    if (!parseWardenCheatChecksHeader(plain, out)) return false;
    const size_t end = plain.size() - 1;   // the xor byte
    size_t pos = out.checksBegin;
    while (pos < end) {
        const WardenCheckKind kind = decodeWardenCheck(plain[pos], out.xorByte, opcodes);
        size_t size = 0;
        switch (kind) {
            case WardenCheckKind::Timing: size = 0; break;
            case WardenCheckKind::Mem:    size = 6; break;
            case WardenCheckKind::PageA:
            case WardenCheckKind::PageB:  size = 29; break;
            case WardenCheckKind::Mpq:
            case WardenCheckKind::Lua:    size = 1; break;
            case WardenCheckKind::Driver: size = 25; break;
            case WardenCheckKind::Module: size = 24; break;
            case WardenCheckKind::Proc:   size = 30; break;   // commented out in AzerothCore; never sent
            case WardenCheckKind::Unknown: return false;
        }
        if (pos + 1 + size > end) return false;
        out.checks.push_back({kind, pos + 1, size});
        pos += 1 + size;
    }
    return pos == end;
}

uint32_t wardenChecksum(const std::vector<uint8_t>& data) {
    const auto h = auth::Crypto::sha1(data);
    uint32_t sum = 0;
    for (size_t i = 0; i + 3 < h.size() && i < 20; i += 4)
        sum ^= static_cast<uint32_t>(h[i]) | (static_cast<uint32_t>(h[i + 1]) << 8) |
               (static_cast<uint32_t>(h[i + 2]) << 16) | (static_cast<uint32_t>(h[i + 3]) << 24);
    return sum;
}

std::vector<uint8_t> buildWardenCheatChecksResult(const std::vector<uint8_t>& resultData) {
    const uint16_t len = static_cast<uint16_t>(resultData.size());
    const uint32_t sum = wardenChecksum(resultData);
    std::vector<uint8_t> out{WARDEN_CMSG_CHEAT_CHECKS_RESULT,
                             static_cast<uint8_t>(len & 0xFF), static_cast<uint8_t>(len >> 8),
                             static_cast<uint8_t>(sum), static_cast<uint8_t>(sum >> 8),
                             static_cast<uint8_t>(sum >> 16), static_cast<uint8_t>(sum >> 24)};
    out.insert(out.end(), resultData.begin(), resultData.end());
    return out;
}

network::Packet wardenDataPacket(const std::vector<uint8_t>& encrypted) {
    network::Packet p(wireOpcode(Opcode::CMSG_WARDEN_DATA));
    if (!encrypted.empty()) p.writeBytes(encrypted.data(), encrypted.size());
    return p;
}

} // namespace game
} // namespace wowee
