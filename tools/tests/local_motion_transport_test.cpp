// P16 LocalTravelNetwork's port of TransportMgr::GeneratePath and MotionTransport::Update (AzerothCore 4e80596) on a
// made-up path shaped like the Icecrown gunships': ten nodes, the first and last spline controls, stop frames (actionFlag 2,
// a 5 s delay) with arrival events at the second, sixth and eighth.
#include "game/local_travel.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
using namespace wowee::game;

static std::vector<LocalTaxiWaypoint> gunshipLikePath() {
    std::vector<LocalTaxiWaypoint> path;
    const float xyz[10][3] = {{0, 0, 100}, {200, 10, 120}, {320, -20, 260}, {440, -100, 300}, {460, -260, 330},
                              {300, -380, 380}, {120, -350, 420}, {80, -250, 440}, {130, -160, 436}, {160, -130, 430}};
    for (uint32_t i = 0; i < 10; ++i) {
        LocalTaxiWaypoint w; w.pathId = 1; w.index = i; w.mapId = 631; w.x = xyz[i][0]; w.y = xyz[i][1]; w.z = xyz[i][2];
        if (i == 1 || i == 5 || i == 7) { w.flags = 2; w.delaySeconds = 5; w.arrivalEvent = 100 + i; }
        path.push_back(w);
    }
    return path;
}

int main() {
    LocalMotionTransportTemplate tmpl; tmpl.entry = 1; tmpl.speed = 20; tmpl.accel = 10; tmpl.canBeStopped = true;
    assert(LocalTravelNetwork::buildMotionTemplate(tmpl, gunshipLikePath()));
    // The first and last nodes are spline controls only; the frames are nodes 1..8.
    assert(tmpl.keyFrames.size() == 8 && tmpl.keyFrames.front().node.index == 1 && tmpl.keyFrames.back().node.index == 8);
    assert(tmpl.keyFrames.back().teleport && tmpl.splines.size() == 1 && tmpl.mapId == 631);
    assert(tmpl.keyFrames[0].arriveTime == 0 && tmpl.keyFrames[0].departureTime == 5000);
    assert(tmpl.keyFrames[4].stopFrame() && tmpl.keyFrames[4].departureTime == tmpl.keyFrames[4].arriveTime + 5000);
    assert(tmpl.pathTime == tmpl.keyFrames.back().departureTime && tmpl.pathTime > tmpl.keyFrames[6].departureTime);
    assert(std::abs(tmpl.accelTime - 2.f) < 1e-6f && std::abs(tmpl.accelDist - 20.f) < 1e-5f);
    float total = 0; for (const auto& k : tmpl.keyFrames) total += k.distFromPrev;
    assert(total > 800 && total < 2000);

    LocalMotionTransport ship;
    assert(LocalTravelNetwork::createMotionTransport(tmpl, 7, ship));
    assert(ship.x == 200 && ship.y == 10 && ship.goState == 0 && ship.instanceId == 7);
    std::vector<uint32_t> events;
    // First update: the first frame's arrival event; the instance's ProcessEvent answers it with EnableMovement(false).
    LocalTravelNetwork::updateMotionTransport(tmpl, ship, 100, events);
    assert(events.size() == 1 && events[0] == 101);
    ship.pendingStop = true; events.clear();
    for (int i = 0; i < 200; ++i) LocalTravelNetwork::updateMotionTransport(tmpl, ship, 100, events);
    // Held at the stop: GO_STATE_READY, the progress put back on the frame's arrival time and no longer advancing.
    assert(events.empty() && !ship.moving && ship.goState == 1 && ship.pathProgress == 0 && ship.x == 200);
    // EnableMovement(true): the 5 s wait, then the leg to node 5, whose arrival stops it again.
    ship.pendingStop = false;
    uint32_t elapsed = 0;
    while (events.empty() && elapsed < 600000) { LocalTravelNetwork::updateMotionTransport(tmpl, ship, 50, events); elapsed += 50; }
    assert(events.size() == 1 && events[0] == 105 && ship.currentFrame == 4);
    assert(elapsed >= tmpl.keyFrames[4].arriveTime && elapsed < tmpl.keyFrames[4].arriveTime + 100);
    assert(std::hypot(ship.x - 300, ship.y + 380) < 3 && std::abs(ship.z - 380) < 3);
    ship.pendingStop = true; events.clear();
    const auto held = ship;
    for (int i = 0; i < 100; ++i) LocalTravelNetwork::updateMotionTransport(tmpl, ship, 100, events);
    assert(events.empty() && ship.x == held.x && ship.pathProgress == tmpl.keyFrames[4].arriveTime);
    // Determinism: a copy (a LAN guest's) advances identically.
    ship.pendingStop = false;
    auto guest = ship;
    for (int i = 0; i < 300; ++i) {
        std::vector<uint32_t> a, b;
        LocalTravelNetwork::updateMotionTransport(tmpl, ship, 33, a);
        LocalTravelNetwork::updateMotionTransport(tmpl, guest, 33, b);
        assert(a == b && ship.x == guest.x && ship.y == guest.y && ship.z == guest.z && ship.currentFrame == guest.currentFrame);
    }
    // Left running, it reaches node 7 and then wraps: the last frame teleports it to the first, whose arrival event fires again.
    events.clear(); elapsed = 0;
    while (std::count(events.begin(), events.end(), 101u) == 0 && elapsed < 600000) {
        LocalTravelNetwork::updateMotionTransport(tmpl, ship, 50, events); elapsed += 50;
    }
    assert(events.size() == 2 && events[0] == 107 && events[1] == 101 && ship.currentFrame == 0);
    const auto state = LocalTravelNetwork::motionTransportState(ship);
    assert(state.instanceId == 7 && state.mapId == 631 && std::abs(state.x - 200) < 1e-3f);
    // A template that cannot be stopped ignores EnableMovement: GO_STATE_READY from creation.
    LocalMotionTransportTemplate fixed = tmpl; fixed.canBeStopped = false;
    LocalMotionTransport ferry; assert(LocalTravelNetwork::createMotionTransport(fixed, 0, ferry) && ferry.goState == 1);
    std::cout << "local_motion_transport_test passed (path " << tmpl.pathTime << " ms)\n";
    return 0;
}
