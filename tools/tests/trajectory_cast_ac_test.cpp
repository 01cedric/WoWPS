// 4.1970 trajectory casting against AzerothCore 4e80596 (game/trajectory_cast.hpp):
//  - CMSG_CAST_SPELL with castFlags 0x02 read back the way WorldSession::HandleCastSpellOpcode, SpellCastTargets::Read
//    and HandleClientCastFlags read it;
//  - the arc's landing point checked against the closed form, and against the parabola Spell::SelectImplicitTrajTargets
//    reconstructs from source, destination and elevation: a = (dz - d tan e) / d^2 must equal -g / (2 v^2 cos^2 e) with
//    Movement::gravity, so AzerothCore's arc passes through the destination this client sends;
//  - CMSG_UPDATE_MISSILE_TRAJECTORY read back as HandleUpdateMissileTrajectory reads it.
#include "game/trajectory_cast.hpp"
#include "game/opcode_table.hpp"
#include "game/opcodes.hpp"
#include "network/packet.hpp"
#include <cmath>
#include <cstdio>
#include <optional>

using namespace wowee;
using namespace wowee::game;

static int failures = 0, checked = 0;
#define CHECK(cond) do { ++checked; if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)
static bool near(float a, float b, float eps) { return std::fabs(a - b) <= eps; }

static float acParabolaA(const TrajectoryShot& s) {
    const float d = std::hypot(s.dstX - s.srcX, s.dstY - s.srcY);
    return ((s.dstZ - s.srcZ) - d * std::tan(s.elevation)) / (d * d);
}
static float expectedA(const TrajectoryShot& s) {
    const float c = std::cos(s.elevation);
    return -kTrajectoryGravity / (2.0f * s.speed * s.speed * c * c);
}

static void flatGround() {
    // Launched from the ground at 30 degrees, 40 yd/s: lands at v^2 sin(2e) / g.
    const float e = 0.5235988f, v = 40.0f;
    auto flat = [](float, float) -> std::optional<float> { return 100.0f; };
    const auto s = solveTrajectory(1000.0f, 2000.0f, 100.0f, 0.0f, e, v, 300.0f, flat);
    const float want = v * v * std::sin(2.0f * e) / kTrajectoryGravity;
    CHECK(s.groundHit);
    CHECK(near(std::hypot(s.dstX - 1000.0f, s.dstY - 2000.0f), want, 0.25f));
    CHECK(near(s.dstY, 2000.0f, 1e-3f));          // facing 0: along +x
    CHECK(near(s.dstZ, 100.0f, 0.5f));
    CHECK(near(acParabolaA(s), expectedA(s), 1e-4f));
}

static void fromAHull() {
    // From 6 yd above the ground, facing +y, 15 degrees at 30 yd/s: the positive root of z(d) = -6.
    const float e = 0.2617994f, v = 30.0f, h = 6.0f;
    auto ground = [](float, float) -> std::optional<float> { return 0.0f; };
    const auto s = solveTrajectory(0.0f, 0.0f, h, 1.5707963f, e, v, 300.0f, ground);
    const float a = -kTrajectoryGravity / (2.0f * v * v * std::cos(e) * std::cos(e)), b = std::tan(e);
    const float want = (-b - std::sqrt(b * b - 4.0f * a * h)) / (2.0f * a);
    CHECK(s.groundHit);
    CHECK(near(s.dstY, want, 0.25f) && near(s.dstX, 0.0f, 1e-3f));
    CHECK(near(acParabolaA(s), expectedA(s), 1e-4f));
}

static void maxRange() {
    // No ground known along the arc: the point on the arc at the spell's range.
    auto none = [](float, float) -> std::optional<float> { return std::nullopt; };
    const auto s = solveTrajectory(0.0f, 0.0f, 0.0f, 0.0f, 0.7f, 50.0f, 60.0f, none);
    CHECK(!s.groundHit);
    CHECK(near(s.dstX, 60.0f, 1e-3f));
    CHECK(near(acParabolaA(s), expectedA(s), 1e-4f));
}

// HandleCastSpellOpcode: uint8 castCount, uint32 spellId, uint8 castFlags; SpellCastTargets::Read: uint32 mask,
// SOURCE_LOCATION (packed transport guid, x, y, z), DEST_LOCATION (packed transport guid, x, y, z);
// HandleClientCastFlags (castFlags & 0x02): float elevation, float speed, uint8 hasMovementData.
static void castPacket() {
    TrajectoryShot s;
    s.srcX = 5100.5f; s.srcY = 2800.25f; s.srcZ = 409.0f;
    s.dstX = 5160.0f; s.dstY = 2810.0f; s.dstZ = 401.5f;
    s.elevation = 0.35f; s.speed = 70.0f;
    auto p = buildTrajectoryCast(57609, 7, s);
    CHECK(p.getOpcode() == wireOpcode(Opcode::CMSG_CAST_SPELL));
    CHECK(p.readUInt8() == 7);
    CHECK(p.readUInt32() == 57609u);
    CHECK(p.readUInt8() == 0x02);
    CHECK(p.readUInt32() == 0x60u);
    CHECK(p.readPackedGuid() == 0);
    CHECK(p.readFloat() == s.srcX && p.readFloat() == s.srcY && p.readFloat() == s.srcZ);
    CHECK(p.readPackedGuid() == 0);
    CHECK(p.readFloat() == s.dstX && p.readFloat() == s.dstY && p.readFloat() == s.dstZ);
    CHECK(p.readFloat() == s.elevation);
    CHECK(p.readFloat() == s.speed);
    CHECK(p.readUInt8() == 0);
    CHECK(p.getReadPos() == p.getSize());
}

// HandleUpdateMissileTrajectory: `guid >> spellId >> elevation >> speed`, cur x, y, z, target x, y, z, uint8 moveStop.
static void updateTrajectory() {
    TrajectoryShot s;
    s.srcX = 1; s.srcY = 2; s.srcZ = 3; s.dstX = 40; s.dstY = 5; s.dstZ = 1; s.elevation = 0.4f; s.speed = 55;
    auto p = buildUpdateMissileTrajectory(0xF150007D4A000123ull, 57609, s);
    CHECK(p.getOpcode() == wireOpcode(Opcode::CMSG_UPDATE_MISSILE_TRAJECTORY));
    CHECK(p.readUInt64() == 0xF150007D4A000123ull);
    CHECK(p.readUInt32() == 57609u);
    CHECK(p.readFloat() == 0.4f && p.readFloat() == 55.0f);
    CHECK(p.readFloat() == 1.0f && p.readFloat() == 2.0f && p.readFloat() == 3.0f);
    CHECK(p.readFloat() == 40.0f && p.readFloat() == 5.0f && p.readFloat() == 1.0f);
    CHECK(p.readUInt8() == 0);
    CHECK(p.getReadPos() == p.getSize());
}

int main(int argc, char** argv) {
    if (argc != 2) { std::fprintf(stderr, "usage: %s opcodes.json\n", argv[0]); return 2; }
    OpcodeTable table;
    if (!table.loadFromJson(argv[1])) { std::fprintf(stderr, "cannot load %s\n", argv[1]); return 2; }
    setActiveOpcodeTable(&table);
    flatGround();
    fromAHull();
    maxRange();
    castPacket();
    updateTrajectory();
    if (failures) { std::fprintf(stderr, "trajectory cast vs AzerothCore: %d failure(s)\n", failures); return 1; }
    std::printf("trajectory cast vs AzerothCore: all passed (%d checks)\n", checked);
    return 0;
}
