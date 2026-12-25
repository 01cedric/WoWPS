#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace wowee {
namespace network { class Packet; }
namespace game {

/**
 * 4.1894 The Warden handshake as AzerothCore 4e80596 sends it and the client must answer it, at the
 * plaintext level (SMSG_WARDEN_DATA / CMSG_WARDEN_DATA bodies are RC4 under the session-derived keys,
 * WardenCrypto). Pulled out of warden_handler.cpp so tools/tests/wotlk_warden_packets_test.cpp can build
 * each message the way AzerothCore writes it and read each answer the way AzerothCore reads it.
 *
 * Server to client (packed structs, Warden.h):
 *   WardenModuleUse       Warden::RequestModule:      uint8 0, uint8 ModuleId[16], uint8 ModuleKey[16], uint32 Size
 *   WardenModuleTransfer  Warden::SendModuleToClient: uint8 1, uint16 DataSize (<= 500), uint8 Data[DataSize]
 *   WardenHashRequest     WardenWin::RequestHash:     uint8 5, uint8 Seed[16]
 * Client to server, read by WorldSession::HandleWardenDataOpcode after `recvData >> opcode`:
 *   0 WARDEN_CMSG_MODULE_MISSING -> Warden::SendModuleToClient (nothing more read)
 *   1 WARDEN_CMSG_MODULE_OK      -> WardenWin::RequestHash      (nothing more read)
 *   4 WARDEN_CMSG_HASH_RESULT    -> WardenWin::HandleHashResult compares the 20 bytes after the opcode
 *                                   with the module's ClientKeySeedHash
 *
 * The cheat-check exchange (4.1894):
 *   WardenWin::RequestChecks:  uint8 2, the string table (uint8 len, bytes)... ended by uint8 0, then
 *     TIMING_CHECK ^ xor first and every check as uint8 (type ^ xor) and its body:
 *       MEM_CHECK      uint8 0 (module name index), uint32 address, uint8 length          6 bytes
 *       PAGE_CHECK_A/B 24 bytes (seed, SHA1), uint32 address, uint8 length               29 bytes
 *       MPQ_CHECK      uint8 string index                                                  1 byte
 *       LUA_EVAL_CHECK uint8 string index                                                  1 byte
 *       DRIVER_CHECK   24 bytes (seed, SHA1), uint8 string index                          25 bytes
 *       MODULE_CHECK   4-byte seed, HMAC-SHA1 of the module name                          24 bytes
 *       TIMING_CHECK   nothing
 *     and last the xor byte itself (the session's input key byte 0).
 *   WardenWin::HandleData reads the answer after the opcode: uint16 Length (all that follows the checksum),
 *     uint32 Checksum (Warden::BuildChecksum: the five SHA1 words of the payload xored), then the timing
 *     result (uint8, non-zero, + uint32 ticks) and per check: MEM uint8 0 + `length` bytes (anything else
 *     alone fails), PAGE/DRIVER/MODULE one byte (0xE9: not found), LUA uint8 (0 + uint8 len + string),
 *     MPQ uint8 0 + 20-byte SHA1 (anything else alone fails).
 * The check opcodes are the module's; the client loads them with the module (warden_handler.cpp,
 * wardenCheckOpcodes_ in READ_MEMORY, FIND_MODULE, PAGE_A, PAGE_B, MPQ, LUA, PROC, DRIVER, TIMING order).
 */

struct WardenModuleUseData {
    std::array<uint8_t, 16> moduleId{};
    std::array<uint8_t, 16> moduleKey{};
    uint32_t size = 0;
};
/// WardenModuleUse: false unless the 37 bytes are there and the command is 0.
bool parseWardenModuleUse(const std::vector<uint8_t>& plain, WardenModuleUseData& out);
/// WardenModuleTransfer: appends the chunk; false unless the command is 1 and DataSize bytes follow.
bool parseWardenModuleCache(const std::vector<uint8_t>& plain, std::vector<uint8_t>& chunk);
/// WardenHashRequest: false unless the 17 bytes are there and the command is 5.
bool parseWardenHashRequest(const std::vector<uint8_t>& plain, std::array<uint8_t, 16>& seed);

/// The client's answers, plaintext.
std::vector<uint8_t> wardenModuleMissing();
std::vector<uint8_t> wardenModuleOk();
std::vector<uint8_t> wardenHashResult(const uint8_t reply[20]);

enum class WardenCheckKind : uint8_t { Mem, Module, PageA, PageB, Mpq, Lua, Proc, Driver, Timing, Unknown };
/// The scan opcodes in wardenCheckOpcodes_ order; acWardenCheckOpcodes() is AzerothCore's WardenCheckType set
/// (Warden.h: 0xF3, 0xD9, 0xB2, 0xBF, 0x98, 139, 0x7E, 0x71, 0x57).
using WardenCheckOpcodes = std::array<uint8_t, 9>;
WardenCheckOpcodes acWardenCheckOpcodes();
WardenCheckKind decodeWardenCheck(uint8_t raw, uint8_t xorByte, const WardenCheckOpcodes& opcodes);

struct WardenCheckEntry { WardenCheckKind kind = WardenCheckKind::Unknown; size_t bodyOffset = 0; size_t bodySize = 0; };
struct WardenCheatChecksRequest {
    std::vector<std::string> strings;
    uint8_t xorByte = 0;
    size_t checksBegin = 0;                 // first check's type byte
    std::vector<WardenCheckEntry> checks;   // filled by parseWardenCheatChecksRequest
};
/// The string table and the xor byte only (command 2 required).
bool parseWardenCheatChecksHeader(const std::vector<uint8_t>& plain, WardenCheatChecksRequest& out);
/// The whole WardenWin::RequestChecks layout: false unless every check decodes and the bodies end exactly at
/// the xor byte.
bool parseWardenCheatChecksRequest(const std::vector<uint8_t>& plain, const WardenCheckOpcodes& opcodes,
                                   WardenCheatChecksRequest& out);
/// The client's answer: uint8 2, uint16 length, uint32 checksum (Warden::BuildChecksum), the results.
std::vector<uint8_t> buildWardenCheatChecksResult(const std::vector<uint8_t>& resultData);
uint32_t wardenChecksum(const std::vector<uint8_t>& data);

/// CMSG_WARDEN_DATA carrying an already encrypted body.
network::Packet wardenDataPacket(const std::vector<uint8_t>& encrypted);

} // namespace game
} // namespace wowee
