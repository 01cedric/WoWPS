#pragma once

#include "auth/auth_opcodes.hpp"
#include "network/packet.hpp"
#include <string>
#include <vector>
#include <cstdint>
#include <array>

namespace wowee {
namespace auth {

// Client build and version information
struct ClientInfo {
    uint8_t majorVersion = 3;
    uint8_t minorVersion = 3;
    uint8_t patchVersion = 5;
    uint16_t build = 12340;  // 3.3.5a
    uint8_t protocolVersion = 8; // SRP auth protocol version
    bool legacyVanillaRealmList = false; // Vanilla realm list layout can pair with auth protocol 8.
    std::string game = "WoW";
    std::string platform = "x86";
    std::string os = "Win";
    std::string locale = "enUS";
    uint32_t timezone = 0;
};

// LOGON_CHALLENGE packet builder
class LogonChallengePacket {
public:
    static network::Packet build(const std::string& account, const ClientInfo& info = ClientInfo());
};

// AUTH_RECONNECT_CHALLENGE - AzerothCore 4e80596 AuthSession::HandleReconnectChallenge reads the same
// sAuthLogonChallenge_C as the logon challenge, under command 0x02.
class ReconnectChallengePacket {
public:
    static network::Packet build(const std::string& account, const ClientInfo& info = ClientInfo());
};

// ReconnectChallengeCallback's answer: uint8 result; on WOW_SUCCESS the 16-byte reconnect proof (random) and the
// 16-byte VersionChallenge. Unlike the logon answer there is no leading protocol byte.
struct ReconnectChallengeResponse {
    uint8_t result = 0xFF;
    std::array<uint8_t, 16> reconnectProof{};
    std::array<uint8_t, 16> versionChallenge{};
    [[nodiscard]] bool isSuccess() const { return result == 0; }
};
class ReconnectChallengeResponseParser {
public:
    [[nodiscard]] static bool parse(network::Packet& packet, ReconnectChallengeResponse& response);
};

// AUTH_RECONNECT_PROOF - sAuthReconnectProof_C: uint8 R1[16], R2[20] = SHA1(login, R1, reconnectProof, K),
// R3[20] = SHA1(R1, 20 zero bytes) (AuthSession::VerifyVersion's reconnect form), uint8 number_of_keys.
class ReconnectProofPacket {
public:
    static network::Packet build(const std::array<uint8_t, 16>& R1, const std::vector<uint8_t>& R2,
                                 const std::vector<uint8_t>& R3);
    static std::vector<uint8_t> proofR2(const std::string& login, const std::array<uint8_t, 16>& R1,
                                        const std::array<uint8_t, 16>& reconnectProof,
                                        const std::vector<uint8_t>& sessionKey);
    static std::vector<uint8_t> proofR3(const std::array<uint8_t, 16>& R1);
};

// HandleReconnectProof's answer: uint8 result; on WOW_SUCCESS a uint16 LoginFlags.
struct ReconnectProofResponse {
    uint8_t result = 0xFF;
    uint16_t loginFlags = 0;
    [[nodiscard]] bool isSuccess() const { return result == 0; }
};
class ReconnectProofResponseParser {
public:
    [[nodiscard]] static bool parse(network::Packet& packet, ReconnectProofResponse& response);
};

// LOGON_CHALLENGE response data
struct LogonChallengeResponse {
    AuthResult result;
    std::vector<uint8_t> B;     // Server public ephemeral (32 bytes)
    std::vector<uint8_t> g;     // Generator (variable, usually 1 byte)
    std::vector<uint8_t> N;     // Prime modulus (variable, usually 256 bytes)
    std::vector<uint8_t> salt;  // Salt (32 bytes)
    std::array<uint8_t, 16> checksumSalt{}; // aka "crc_salt"/integrity salt
    uint8_t securityFlags;

    // PIN extension (securityFlags & 0x01)
    uint32_t pinGridSeed = 0;
    std::array<uint8_t, 16> pinSalt{};

    // Authenticator extension (securityFlags & 0x04)
    uint8_t authenticatorRequired = 0;

    [[nodiscard]] bool isSuccess() const { return result == AuthResult::SUCCESS; }
};

// LOGON_CHALLENGE response parser
class LogonChallengeResponseParser {
public:
    [[nodiscard]] static bool parse(network::Packet& packet, LogonChallengeResponse& response);
};

// LOGON_PROOF packet builder
class LogonProofPacket {
public:
    static network::Packet build(const std::vector<uint8_t>& A,
                                  const std::vector<uint8_t>& M1);
    // Legacy (protocol < 8): A(32) + M1(20) + crc(20) + number_of_keys(1). No securityFlags byte.
    static network::Packet buildLegacy(const std::vector<uint8_t>& A,
                                       const std::vector<uint8_t>& M1);
    static network::Packet buildLegacy(const std::vector<uint8_t>& A,
                                       const std::vector<uint8_t>& M1,
                                       const std::array<uint8_t, 20>* crcHash);
    static network::Packet build(const std::vector<uint8_t>& A,
                                  const std::vector<uint8_t>& M1,
                                  uint8_t securityFlags,
                                  const std::array<uint8_t, 20>* crcHash,
                                  const std::array<uint8_t, 16>* pinClientSalt,
                                  const std::array<uint8_t, 20>* pinHash);
};

// AUTHENTICATOR token packet builder (opcode 0x04 on many TrinityCore-derived servers)
class AuthenticatorTokenPacket {
public:
    static network::Packet build(const std::string& token);
};

// LOGON_PROOF response data
struct LogonProofResponse {
    uint8_t status;
    std::vector<uint8_t> M2;  // Server proof (20 bytes)
    uint32_t accountFlags = 0;  // 4.1968 sAuthLogonProof_S
    uint32_t surveyId = 0;
    uint16_t loginFlags = 0;

    [[nodiscard]] bool isSuccess() const { return status == 0; }
};

// LOGON_PROOF response parser
class LogonProofResponseParser {
public:
    [[nodiscard]] static bool parse(network::Packet& packet, LogonProofResponse& response);
};

// Realm data structure
struct Realm {
    uint8_t icon;
    uint8_t lock;
    uint8_t flags;
    std::string name;
    std::string address;
    float population;
    uint8_t characters;
    uint8_t timezone;
    uint8_t id;

    // Version info (conditional - only if flags & 0x04)
    uint8_t majorVersion = 0;
    uint8_t minorVersion = 0;
    uint8_t patchVersion = 0;
    uint16_t build = 0;

    [[nodiscard]] bool hasVersionInfo() const { return (flags & 0x04) != 0; }
};

// REALM_LIST packet builder
class RealmListPacket {
public:
    static network::Packet build();
};

// REALM_LIST response data
struct RealmListResponse {
    std::vector<Realm> realms;
};

// REALM_LIST response parser
class RealmListResponseParser {
public:
    // legacyVanillaLayout: vanilla/classic uses uint8 realmCount and uint32 icon;
    // TBC/WotLK use uint16 realmCount and byte-sized icon/lock/flags.
    [[nodiscard]] static bool parse(network::Packet& packet, RealmListResponse& response, bool legacyVanillaLayout = false);
};

} // namespace auth
} // namespace wowee
