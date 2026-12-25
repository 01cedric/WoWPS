// 4.1968 the logon (authserver) packets of the 3.3.5a client against AzerothCore 4e80596
// src/server/apps/authserver/Server/AuthSession.cpp: the client requests read back with AC's packed structs
// (sAuthLogonChallenge_C, sAuthLogonProof_C, REALM_LIST_PACKET_SIZE), the server answers built byte for byte the way
// AC's handlers write them and read with the client's parsers.
//
// Covered: AUTH_LOGON_CHALLENGE, AUTH_LOGON_PROOF, REALM_LIST, and (4.1969) AUTH_RECONNECT_CHALLENGE /
// AUTH_RECONNECT_PROOF with AC's own digest (HandleReconnectProof, VerifyVersion's reconnect form) recomputed here
// with OpenSSL.
#include "auth/auth_packets.hpp"
#include "auth/auth_opcodes.hpp"
#include "network/packet.hpp"
#include <openssl/sha.h>
#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace wowee;

static int failures = 0, checked = 0;
#define CHECK(cond) do { ++checked; if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static std::vector<uint8_t> bytes(const network::Packet& p) { return p.getData(); }
static uint16_t u16(const std::vector<uint8_t>& b, size_t o) { return uint16_t(b[o] | (b[o + 1] << 8)); }

// AUTH_LOGON_CHALLENGE - sAuthLogonChallenge_C after the cmd byte (the client's Packet carries the cmd as its
// opcode): uint8 error, uint16 size (the bytes after the first four), uint8 gamename[4], version1..3, uint16 build,
// uint8 platform[4], os[4], country[4] (each a reversed FourCC: AC reverses platform/os/country back), uint32
// timezone_bias, uint32 ip, uint8 I_len, uint8 I[I_len] - HandleLogonChallenge reads the login as upper case.
static void logonChallenge() {
    auto p = auth::LogonChallengePacket::build("arthas");
    CHECK(p.getOpcode() == uint16_t(auth::AuthOpcode::LOGON_CHALLENGE));
    const auto b = bytes(p);
    CHECK(b.size() == 3 + 30 + 6);
    CHECK(b[0] == 8);                                   // protocol byte (AC reads it as `error`)
    CHECK(u16(b, 1) == b.size() - 3);                   // AC: size = everything after cmd, error, size
    CHECK(std::memcmp(&b[3], "WoW\0", 4) == 0);         // gamename
    CHECK(b[7] == 3 && b[8] == 3 && b[9] == 5);         // 3.3.5
    CHECK(u16(b, 10) == 12340);                         // build
    CHECK(std::memcmp(&b[12], "68x\0", 4) == 0);        // platform "x86" reversed
    CHECK(std::memcmp(&b[16], "niW\0", 4) == 0);        // os "Win" reversed (AC: std::reverse)
    CHECK(std::memcmp(&b[20], "SUne", 4) == 0);         // country "enUS" reversed (AC reads [3],[2],[1],[0])
    CHECK(b[32] == 6);                                  // I_len after timezone_bias (24) and ip (28)
    CHECK(std::memcmp(&b[33], "ARTHAS", 6) == 0);
}

// AUTH_LOGON_PROOF - sAuthLogonProof_C: cmd, A[32], clientM[20], crc_hash[20], number_of_keys, securityFlags;
// AC's handler table takes exactly sizeof(AUTH_LOGON_PROOF_C) == 75 bytes, the cmd included.
static void logonProof() {
    std::vector<uint8_t> A(32), M1(20);
    for (int i = 0; i < 32; ++i) A[size_t(i)] = uint8_t(i + 1);
    for (int i = 0; i < 20; ++i) M1[size_t(i)] = uint8_t(0x80 + i);
    auto p = auth::LogonProofPacket::build(A, M1);
    CHECK(p.getOpcode() == uint16_t(auth::AuthOpcode::LOGON_PROOF));
    const auto b = bytes(p);
    CHECK(b.size() + 1 == 75);
    CHECK(std::memcmp(&b[0], A.data(), 32) == 0);
    CHECK(std::memcmp(&b[32], M1.data(), 20) == 0);
    CHECK(b[72] == 0);                                  // number_of_keys
    CHECK(b[73] == 0);                                  // securityFlags (no PIN / token)
}

// REALM_LIST - REALM_LIST_PACKET_SIZE 5: cmd and a uint32 AC does not read.
static void realmListRequest() {
    auto p = auth::RealmListPacket::build();
    CHECK(p.getOpcode() == uint16_t(auth::AuthOpcode::REALM_LIST));
    CHECK(bytes(p).size() + 1 == 5);
}

static void put(std::vector<uint8_t>& v, uint32_t x, int n) { for (int i = 0; i < n; ++i) v.push_back(uint8_t(x >> (8 * i))); }
static network::Packet server(uint8_t cmd, const std::vector<uint8_t>& body) {
    network::Packet p(cmd);
    for (uint8_t c : body) p.writeUInt8(c);
    return p;
}

// HandleLogonChallenge's success answer (AuthSession.cpp:416..443): uint8 0, uint8 WOW_SUCCESS, B[32], uint8 1, g,
// uint8 32, N[32], s[32], VersionChallenge[16], uint8 securityFlags, then 0x04's uint8 1 (security token).
static void logonChallengeResponse() {
    for (uint8_t flags : {uint8_t(0), uint8_t(0x04)}) {
        std::vector<uint8_t> b{0x00, 0x00};
        for (int i = 0; i < 32; ++i) b.push_back(uint8_t(0x10 + i));   // B
        b.push_back(1); b.push_back(7);                                  // g
        b.push_back(32); for (int i = 0; i < 32; ++i) b.push_back(uint8_t(0xA0 + i)); // N
        for (int i = 0; i < 32; ++i) b.push_back(uint8_t(0x40 + i));   // s
        for (int i = 0; i < 16; ++i) b.push_back(uint8_t(0xC0 + i));   // VersionChallenge
        b.push_back(flags);
        if (flags & 0x04) b.push_back(1);
        auto p = server(0x00, b);
        p.setReadPos(0);
        auth::LogonChallengeResponse r{};
        CHECK(auth::LogonChallengeResponseParser::parse(p, r));
        CHECK(r.isSuccess());
        CHECK(r.B.size() == 32 && r.B[0] == 0x10 && r.B[31] == 0x2F);
        CHECK(r.g.size() == 1 && r.g[0] == 7);
        CHECK(r.N.size() == 32 && r.N[0] == 0xA0);
        CHECK(r.salt.size() == 32 && r.salt[31] == 0x5F);
        CHECK(r.checksumSalt[0] == 0xC0 && r.checksumSalt[15] == 0xCF);
        CHECK(r.securityFlags == flags);
        CHECK(r.authenticatorRequired == ((flags & 0x04) ? 1 : 0));
        CHECK(p.getReadPos() == p.getSize());
    }
    {   // a refusal: uint8 0, uint8 WOW_FAIL_UNKNOWN_ACCOUNT (4) and nothing more
        auto p = server(0x00, {0x00, 0x04});
        p.setReadPos(0);
        auth::LogonChallengeResponse r{};
        CHECK(auth::LogonChallengeResponseParser::parse(p, r));
        CHECK(!r.isSuccess() && r.result == auth::AuthResult::ACCOUNT_INVALID);
    }
}

// HandleLogonProof's success answer for a 3.3.5a build (> 6005): sAuthLogonProof_S after cmd - uint8 error,
// M2[20], uint32 AccountFlags, uint32 SurveyId, uint16 LoginFlags.
static void logonProofResponse() {
    std::vector<uint8_t> b{0x00};
    for (int i = 0; i < 20; ++i) b.push_back(uint8_t(0x60 + i));
    put(b, 0x00800000u, 4); put(b, 0, 4); put(b, 0, 2);
    auto p = server(0x01, b);
    p.setReadPos(0);
    auth::LogonProofResponse r{};
    CHECK(auth::LogonProofResponseParser::parse(p, r));
    CHECK(r.isSuccess());
    CHECK(r.M2.size() == 20 && r.M2[0] == 0x60 && r.M2[19] == 0x73);
    CHECK(r.accountFlags == 0x00800000u);
    CHECK(p.getReadPos() == p.getSize());
}

// HandleRealmList for a 2.x / 3.x client (AuthSession.cpp:784..833): uint16 size, uint32 0, uint16 count, then per
// realm uint8 type, uint8 lock, uint8 flags, cstring name, cstring address, float population, uint8 characters,
// uint8 timezone, uint8 realm id, and with REALM_FLAG_SPECIFYBUILD (0x04) uint8 major, minor, bugfix, uint16 build;
// the list ends uint8 0x10, uint8 0x00.
static void realmListResponse() {
    std::vector<uint8_t> body;
    put(body, 0, 4); put(body, 2, 2);
    auto realm = [&](uint8_t type, uint8_t lock, uint8_t flags, const char* name, const char* addr, float pop,
                     uint8_t chars, uint8_t tz, uint8_t id) {
        body.push_back(type); body.push_back(lock); body.push_back(flags);
        for (const char* c = name; *c; ++c) body.push_back(uint8_t(*c)); body.push_back(0);
        for (const char* c = addr; *c; ++c) body.push_back(uint8_t(*c)); body.push_back(0);
        uint32_t f; std::memcpy(&f, &pop, 4); put(body, f, 4);
        body.push_back(chars); body.push_back(tz); body.push_back(id);
        if (flags & 0x04) { body.push_back(3); body.push_back(3); body.push_back(5); put(body, 12340, 2); }
    };
    realm(1, 0, 0x00, "AzerothCore", "127.0.0.1:8085", 0.5f, 3, 1, 1);
    realm(0, 1, 0x04, "Old Realm", "10.0.0.2:8085", 1.0f, 0, 8, 2);
    body.push_back(0x10); body.push_back(0x00);
    std::vector<uint8_t> b; put(b, uint32_t(body.size()), 2);
    b.insert(b.end(), body.begin(), body.end());
    auto p = server(0x10, b);
    p.setReadPos(0);
    auth::RealmListResponse r;
    CHECK(auth::RealmListResponseParser::parse(p, r));
    CHECK(r.realms.size() == 2);
    if (r.realms.size() == 2) {
        const auto& a = r.realms[0];
        CHECK(a.icon == 1 && a.lock == 0 && a.flags == 0 && a.name == "AzerothCore" && a.address == "127.0.0.1:8085");
        CHECK(a.population == 0.5f && a.characters == 3 && a.timezone == 1 && a.id == 1 && !a.hasVersionInfo());
        const auto& o = r.realms[1];
        CHECK(o.lock == 1 && o.name == "Old Realm" && o.id == 2 && o.hasVersionInfo());
        CHECK(o.majorVersion == 3 && o.minorVersion == 3 && o.patchVersion == 5 && o.build == 12340);
    }
}

// AUTH_RECONNECT_CHALLENGE - HandleReconnectChallenge reads the same sAuthLogonChallenge_C under command 0x02.
static void reconnectChallenge() {
    auto p = auth::ReconnectChallengePacket::build("arthas");
    CHECK(p.getOpcode() == uint16_t(auth::AuthOpcode::RECONNECT_CHALLENGE));
    const auto b = bytes(p);
    const auto l = bytes(auth::LogonChallengePacket::build("arthas"));
    CHECK(b.size() == l.size());
    CHECK(u16(b, 1) == b.size() - 3 && b[32] == 6 && std::memcmp(&b[33], "ARTHAS", 6) == 0);
    CHECK(std::memcmp(&b[3], "WoW\0", 4) == 0 && u16(b, 10) == 12340 && std::memcmp(&b[16], "niW\0", 4) == 0);
}

// ReconnectChallengeCallback: uint8 WOW_SUCCESS, _reconnectProof[16], VersionChallenge[16]; a refusal is the
// result byte alone (WOW_FAIL_UNKNOWN_ACCOUNT).
static void reconnectChallengeResponse() {
    std::vector<uint8_t> b{0x00};
    for (int i = 0; i < 16; ++i) b.push_back(uint8_t(0x30 + i));
    for (int i = 0; i < 16; ++i) b.push_back(uint8_t(0xBA + i));
    auto p = server(0x02, b);
    p.setReadPos(0);
    auth::ReconnectChallengeResponse r;
    CHECK(auth::ReconnectChallengeResponseParser::parse(p, r));
    CHECK(r.isSuccess() && r.reconnectProof[0] == 0x30 && r.reconnectProof[15] == 0x3F && r.versionChallenge[0] == 0xBA);
    CHECK(p.getReadPos() == p.getSize());
    auto q = server(0x02, {0x04});
    q.setReadPos(0);
    auth::ReconnectChallengeResponse f;
    CHECK(auth::ReconnectChallengeResponseParser::parse(q, f) && !f.isSuccess() && f.result == 4);
}

// AUTH_RECONNECT_PROOF - sAuthReconnectProof_C (58 bytes with cmd): R1[16], R2[20], R3[20], number_of_keys.
// HandleReconnectProof accepts R2 == SHA1(_accountInfo.Login, R1, _reconnectProof, _sessionKey) and, with
// StrictVersionCheck, R3 == SHA1(R1, 20 zero bytes).
static void reconnectProof() {
    std::array<uint8_t, 16> R1{}, proof{};
    for (int i = 0; i < 16; ++i) { R1[size_t(i)] = uint8_t(7 * i + 1); proof[size_t(i)] = uint8_t(0x30 + i); }
    std::vector<uint8_t> K(40);
    for (int i = 0; i < 40; ++i) K[size_t(i)] = uint8_t(0xE0 ^ i);
    const std::string login = "ARTHAS";
    std::vector<uint8_t> in(login.begin(), login.end());
    in.insert(in.end(), R1.begin(), R1.end()); in.insert(in.end(), proof.begin(), proof.end()); in.insert(in.end(), K.begin(), K.end());
    unsigned char want2[20]; SHA1(in.data(), in.size(), want2);
    std::vector<uint8_t> v(R1.begin(), R1.end()); v.resize(36, 0);
    unsigned char want3[20]; SHA1(v.data(), v.size(), want3);
    const auto R2 = auth::ReconnectProofPacket::proofR2(login, R1, proof, K);
    const auto R3 = auth::ReconnectProofPacket::proofR3(R1);
    CHECK(R2.size() == 20 && std::memcmp(R2.data(), want2, 20) == 0);
    CHECK(R3.size() == 20 && std::memcmp(R3.data(), want3, 20) == 0);
    auto p = auth::ReconnectProofPacket::build(R1, R2, R3);
    CHECK(p.getOpcode() == uint16_t(auth::AuthOpcode::RECONNECT_PROOF));
    const auto b = bytes(p);
    CHECK(b.size() + 1 == 58);
    CHECK(std::memcmp(&b[0], R1.data(), 16) == 0 && std::memcmp(&b[16], want2, 20) == 0 && std::memcmp(&b[36], want3, 20) == 0);
    CHECK(b[56] == 0);
}

// HandleReconnectProof's answer: uint8 WOW_SUCCESS, uint16 LoginFlags; WOW_FAIL_VERSION_INVALID alone otherwise.
static void reconnectProofResponse() {
    auto p = server(0x03, {0x00, 0x00, 0x00});
    p.setReadPos(0);
    auth::ReconnectProofResponse r;
    CHECK(auth::ReconnectProofResponseParser::parse(p, r) && r.isSuccess() && r.loginFlags == 0);
    CHECK(p.getReadPos() == p.getSize());
    auto q = server(0x03, {0x09});
    q.setReadPos(0);
    auth::ReconnectProofResponse f;
    CHECK(auth::ReconnectProofResponseParser::parse(q, f) && !f.isSuccess() && f.result == 9);
}

int main() {
    logonChallenge();
    logonProof();
    realmListRequest();
    logonChallengeResponse();
    logonProofResponse();
    realmListResponse();
    reconnectChallenge();
    reconnectChallengeResponse();
    reconnectProof();
    reconnectProofResponse();
    if (failures) { std::fprintf(stderr, "auth packets vs AzerothCore: %d failure(s)\n", failures); return 1; }
    std::printf("auth packets vs AzerothCore: all passed (%d checks; AUTH_LOGON_CHALLENGE, AUTH_LOGON_PROOF, AUTH_RECONNECT_CHALLENGE, AUTH_RECONNECT_PROOF, REALM_LIST)\n", checked);
    return 0;
}
