#include "game/local_travel.hpp"
#include <unordered_map>
#include <queue>
#include "core/logger.hpp"

#include <algorithm>
#include <cmath>

namespace wowee::game {
namespace {

float distance3(const LocalTaxiWaypoint& a, const LocalTaxiWaypoint& b) {
    const float dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

} // namespace

bool LocalTravelNetwork::setClientData(std::vector<LocalTaxiNode> nodes,
                                       std::vector<LocalTaxiPath> paths,
                                       std::vector<LocalTaxiWaypoint> waypoints,
                                       std::string& error) {
    if (nodes.empty()) {
        error = "no taxi nodes";
        return false;
    }
    if (paths.empty()) {
        error = "no taxi paths";
        return false;
    }

    std::sort(nodes.begin(), nodes.end(),
              [](const LocalTaxiNode& a, const LocalTaxiNode& b) { return a.id < b.id; });
    nodes.erase(std::unique(nodes.begin(), nodes.end(),
                            [](const LocalTaxiNode& a, const LocalTaxiNode& b) {
                                return a.id == b.id;
                            }),
                nodes.end());

    std::sort(paths.begin(), paths.end(),
              [](const LocalTaxiPath& a, const LocalTaxiPath& b) { return a.id < b.id; });
    paths.erase(std::unique(paths.begin(), paths.end(),
                            [](const LocalTaxiPath& a, const LocalTaxiPath& b) {
                                return a.id == b.id;
                            }),
                paths.end());

    // Group waypoints per path and precompute cumulative distance. Doing it
    // once here is what makes samplePath a binary search instead of a walk
    // over every waypoint of a route, which matters because a transport is
    // sampled every frame and a long flight path has hundreds of points.
    std::sort(waypoints.begin(), waypoints.end(),
              [](const LocalTaxiWaypoint& a, const LocalTaxiWaypoint& b) {
                  if (a.pathId != b.pathId) return a.pathId < b.pathId;
                  return a.index < b.index;
              });

    std::vector<PathGeometry> geometry;
    for (size_t i = 0; i < waypoints.size();) {
        const uint32_t pathId = waypoints[i].pathId;
        PathGeometry geo;
        geo.pathId = pathId;
        size_t j = i;
        while (j < waypoints.size() && waypoints[j].pathId == pathId) {
            geo.points.push_back(waypoints[j]);
            ++j;
        }
        i = j;

        geo.cumulative.assign(geo.points.size(), 0.0f);
        for (size_t k = 1; k < geo.points.size(); ++k) {
            // A path that crosses a map boundary (the Northrend boats do)
            // contributes no distance across the seam: the two halves are in
            // different coordinate spaces and subtracting them is meaningless.
            const float step = geo.points[k].mapId == geo.points[k - 1].mapId
                                   ? distance3(geo.points[k - 1], geo.points[k])
                                   : 0.0f;
            geo.cumulative[k] = geo.cumulative[k - 1] + step;
        }
        geo.length = geo.cumulative.empty() ? 0.0f : geo.cumulative.back();
        geometry.push_back(std::move(geo));
    }

    nodes_ = std::move(nodes);
    paths_ = std::move(paths);
    geometry_ = std::move(geometry);
    // Routes were validated against the previous geometry, so they have to be
    // re-checked rather than carried over.
    transports_.clear();
    transportSchedules_.clear();
    // P16 TransportMgr::LoadTransportTemplates for the script-created MO_TRANSPORTs: GeneratePath on each one's path.
    motionTemplates_.clear();
    {
        struct Row { uint32_t entry, displayId, pathId; float speed, accel; uint32_t crewMap, canBeStopped; const char* name; };
        static constexpr Row kRows[] = {
#include "game/local_instance_transports_generated.inc"
        };
        for (const auto& r : kRows) {
            LocalMotionTransportTemplate tmpl;
            tmpl.entry = r.entry; tmpl.displayId = r.displayId; tmpl.pathId = r.pathId; tmpl.speed = r.speed; tmpl.accel = r.accel;
            tmpl.crewMapId = r.crewMap; tmpl.canBeStopped = r.canBeStopped != 0; tmpl.name = r.name;
            if (buildMotionTemplate(tmpl, this->waypoints(r.pathId))) motionTemplates_.push_back(std::move(tmpl));
        }
    }
    error.clear();
    return true;
}

// ---------------------------------------------------------------- P16 motion transports
// TransportMgr::GeneratePath, Movement::SplineBase (ModeCatmullrom) and MotionTransport::Update / CalculateSegmentPos /
// MoveToNextWaypoint / DoEventIfAny / EnableMovement, AzerothCore 4e80596.
namespace {
using MotionPoint = LocalMotionSpline::Point;
constexpr float kMotionPi = 3.14159265358979323846f;
MotionPoint motionLerp(const MotionPoint& a, const MotionPoint& b, float f) {
    return {a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f, a.z + (b.z - a.z) * f};
}
// C_Evaluate / C_Evaluate_Derivative with s_catmullRomCoeffs: Vector4(t^3, t^2, t, 1) * matrix.
void catmullWeights(float t, bool derivative, float w[4]) {
    static constexpr float m[4][4] = {{-0.5f, 1.5f, -1.5f, 0.5f}, {1.f, -2.5f, 2.f, -0.5f}, {-0.5f, 0.f, 0.5f, 0.f}, {0.f, 1.f, 0.f, 0.f}};
    const float v[4] = {derivative ? 3.f * t * t : t * t * t, derivative ? 2.f * t : t * t, derivative ? 1.f : t, derivative ? 0.f : 1.f};
    for (int j = 0; j < 4; ++j) w[j] = v[0] * m[0][j] + v[1] * m[1][j] + v[2] * m[2][j] + v[3] * m[3][j];
}
MotionPoint catmullAt(const MotionPoint* p, float t, bool derivative) {
    float w[4]; catmullWeights(t, derivative, w);
    return {p[0].x * w[0] + p[1].x * w[1] + p[2].x * w[2] + p[3].x * w[3],
            p[0].y * w[0] + p[1].y * w[1] + p[2].y * w[2] + p[3].y * w[3],
            p[0].z * w[0] + p[1].z * w[1] + p[2].z * w[2] + p[3].z * w[3]};
}
float motionLength(const MotionPoint& a, const MotionPoint& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
// SplineBase::InitCatmullRom (not cyclic, initialOrientation 0) + Spline<double>::initLengths.
LocalMotionSpline catmullSpline(const MotionPoint* controls, size_t count) {
    LocalMotionSpline s;
    s.points.resize(count + 2);
    for (size_t i = 0; i < count; ++i) s.points[i + 1] = controls[i];
    s.points[0] = {controls[0].x - 1.f, controls[0].y, controls[0].z}; // controls[0] - (cos 0, sin 0, 0)
    s.points[count + 1] = controls[count - 1];
    s.lo = 1; s.hi = int(count);
    s.lengths.assign(size_t(s.hi) + 1, 0.0);
    double length = 0;
    for (int i = s.lo; i < s.hi;) { length += s.segmentLength(i); s.lengths[size_t(++i)] = length; }
    return s;
}
float normalizeOrientation(float o) { // Position::NormalizeOrientation
    if (o < 0) { const float mod = -o; return (2 * kMotionPi) - std::fmod(mod, (2 * kMotionPi)); }
    return std::fmod(o, (2 * kMotionPi));
}
}

void LocalMotionSpline::evaluate(int index, float t, float& x, float& y, float& z) const {
    const auto p = catmullAt(&points[size_t(index - 1)], t, false); x = p.x; y = p.y; z = p.z;
}
void LocalMotionSpline::derivative(int index, float t, float& x, float& y, float& z) const {
    const auto p = catmullAt(&points[size_t(index - 1)], t, true); x = p.x; y = p.y; z = p.z;
}
float LocalMotionSpline::segmentLength(int index) const {
    const MotionPoint* p = &points[size_t(index - 1)];
    MotionPoint cur = p[1];
    double length = 0;
    for (int i = 1; i <= 3; ++i) { // STEPS_PER_SEGMENT
        const auto next = catmullAt(p, float(i) / 3.f, false);
        length += motionLength(next, cur); cur = next;
    }
    return float(length);
}

bool LocalTravelNetwork::buildMotionTemplate(LocalMotionTransportTemplate& tmpl, const std::vector<LocalTaxiWaypoint>& path) {
    tmpl.keyFrames.clear(); tmpl.splines.clear();
    if (path.size() < 2 || !(tmpl.speed > 0) || !(tmpl.accel > 0)) return false;
    auto& keyFrames = tmpl.keyFrames;
    std::vector<MotionPoint> splinePath, allPoints;
    bool mapChange = false;
    for (const auto& n : path) allPoints.push_back({n.x, n.y, n.z});
    // Add extra points to allow derivative calculations for all path nodes
    allPoints.insert(allPoints.begin(), motionLerp(allPoints.front(), allPoints[1], -0.2f));
    allPoints.push_back(motionLerp(allPoints.back(), allPoints[allPoints.size() - 2], -0.2f));
    allPoints.push_back(motionLerp(allPoints.back(), allPoints[allPoints.size() - 2], -1.0f));
    // SplineRawInitializer: the points as they are, index_lo 1, index_hi size - 2.
    LocalMotionSpline orientationSpline; orientationSpline.points = allPoints; orientationSpline.lo = 1;
    orientationSpline.hi = int(allPoints.size()) - 2;
    for (size_t i = 0; i < path.size(); ++i) {
        if (!mapChange) {
            const auto& node = path[i];
            if (i != path.size() - 1 && ((node.flags & 1) || node.mapId != path[i + 1].mapId)) {
                if (!keyFrames.empty()) keyFrames.back().teleport = true;
                mapChange = true;
            } else {
                LocalMotionKeyFrame k; k.node = node;
                float hx, hy, hz; orientationSpline.derivative(int(i) + 1, 0.0f, hx, hy, hz);
                k.initialOrientation = normalizeOrientation(std::atan2(hy, hx) + kMotionPi);
                keyFrames.push_back(k);
                splinePath.push_back({node.x, node.y, node.z});
            }
        } else mapChange = false;
    }
    if (splinePath.size() >= 2) { // Remove special catmull-rom spline points
        splinePath.erase(splinePath.begin()); keyFrames.erase(keyFrames.begin());
        splinePath.pop_back(); keyFrames.pop_back();
    }
    if (keyFrames.empty()) return false;
    tmpl.mapId = keyFrames.front().node.mapId;
    // last to first is always "teleport", even for closed paths
    keyFrames.back().teleport = true;
    const float speed = tmpl.speed, accel = tmpl.accel;
    const float accel_dist = 0.5f * speed * speed / accel;
    tmpl.accelTime = speed / accel; tmpl.accelDist = accel_dist;
    int32_t firstStop = -1, lastStop = -1;
    // first cell is arrived at by teleportation :S
    keyFrames[0].distFromPrev = 0; keyFrames[0].index = 1;
    if (keyFrames[0].stopFrame()) { firstStop = 0; lastStop = 0; }
    // find the rest of the distances between key points; every path segment has its own spline
    size_t start = 0;
    for (size_t i = 1; i < keyFrames.size(); ++i) {
        if (keyFrames[i - 1].teleport || i + 1 == keyFrames.size()) {
            const size_t extra = !keyFrames[i - 1].teleport ? 1 : 0;
            if (i - start + extra < 2) return false; // SplineBase needs two controls
            const int splineIndex = int(tmpl.splines.size());
            tmpl.splines.push_back(catmullSpline(&splinePath[start], i - start + extra));
            const auto& spline = tmpl.splines.back();
            for (size_t j = start; j < i + extra; ++j) {
                keyFrames[j].index = uint32_t(j - start + 1);
                keyFrames[j].distFromPrev = float(spline.length(int(j - start), int(j + 1 - start)));
                if (j > 0) keyFrames[j - 1].nextDistFromPrev = keyFrames[j].distFromPrev;
                keyFrames[j].spline = splineIndex;
            }
            if (keyFrames[i - 1].teleport) {
                keyFrames[i].index = uint32_t(i - start + 1);
                keyFrames[i].distFromPrev = 0.0f;
                keyFrames[i - 1].nextDistFromPrev = 0.0f;
                keyFrames[i].spline = splineIndex;
            }
            start = i;
        }
        if (keyFrames[i].stopFrame()) { // remember first stop frame
            if (firstStop == -1) firstStop = int32_t(i);
            lastStop = int32_t(i);
        }
    }
    keyFrames.back().nextDistFromPrev = keyFrames.front().distFromPrev;
    if (firstStop == -1 || lastStop == -1) firstStop = lastStop = 0;
    const int32_t n = int32_t(keyFrames.size());
    // at stopping keyframes, we define distSinceStop == 0, and distUntilStop is to the next stopping keyframe.
    float tmpDist = 0.0f;
    for (int32_t i = 0; i < n; ++i) {
        const int32_t j = (i + lastStop) % n;
        if (keyFrames[j].stopFrame() || j == lastStop) tmpDist = 0.0f;
        else tmpDist += keyFrames[j].distFromPrev;
        keyFrames[j].distSinceStop = tmpDist;
    }
    tmpDist = 0.0f;
    for (int32_t i = n - 1; i >= 0; i--) {
        const int32_t j = (i + firstStop) % n;
        tmpDist += keyFrames[(j + 1) % n].distFromPrev;
        keyFrames[j].distUntilStop = tmpDist;
        if (keyFrames[j].stopFrame() || j == firstStop) tmpDist = 0.0f;
    }
    for (auto& k : keyFrames) {
        const float total_dist = k.distSinceStop + k.distUntilStop;
        if (total_dist < 2 * accel_dist) { // won't reach full speed
            if (k.distSinceStop < k.distUntilStop) { // is still accelerating
                const float segment_time = 2.0f * std::sqrt((k.distUntilStop + k.distSinceStop) / accel);
                k.timeTo = segment_time - std::sqrt(2 * k.distSinceStop / accel);
            } else k.timeTo = std::sqrt(2 * k.distUntilStop / accel); // slowing down
        } else if (k.distSinceStop < accel_dist) { // still accelerating (but will reach full speed)
            const float segment_time = (k.distUntilStop + k.distSinceStop) / speed + (speed / accel);
            k.timeTo = segment_time - std::sqrt(2 * k.distSinceStop / accel);
        } else if (k.distUntilStop < accel_dist) k.timeTo = std::sqrt(2 * k.distUntilStop / accel); // already slowing down
        else k.timeTo = (k.distUntilStop / speed) + (0.5f * speed / accel); // at full speed
    }
    // calculate tFrom times from tTo times
    float segmentTime = 0.0f;
    for (int32_t i = 0; i < n; ++i) {
        const int32_t j = (i + lastStop) % n;
        if (keyFrames[j].stopFrame() || j == lastStop) segmentTime = keyFrames[j].timeTo;
        keyFrames[j].timeFrom = segmentTime - keyFrames[j].timeTo;
    }
    // calculate path times
    keyFrames[0].arriveTime = 0;
    float curPathTime = 0.0f;
    if (keyFrames[0].stopFrame()) {
        curPathTime = float(keyFrames[0].node.delaySeconds);
        keyFrames[0].departureTime = uint32_t(curPathTime * 1000);
    }
    for (int32_t i = 1; i < n; ++i) {
        curPathTime += keyFrames[i - 1].timeTo;
        if (keyFrames[i].stopFrame()) {
            keyFrames[i].arriveTime = uint32_t(curPathTime * 1000);
            keyFrames[i - 1].nextArriveTime = keyFrames[i].arriveTime;
            curPathTime += float(keyFrames[i].node.delaySeconds);
            keyFrames[i].departureTime = uint32_t(curPathTime * 1000);
        } else {
            curPathTime -= keyFrames[i].timeTo;
            keyFrames[i].arriveTime = uint32_t(curPathTime * 1000);
            keyFrames[i - 1].nextArriveTime = keyFrames[i].arriveTime;
            keyFrames[i].departureTime = keyFrames[i].arriveTime;
        }
    }
    keyFrames.back().nextArriveTime = keyFrames.back().departureTime;
    tmpl.pathTime = keyFrames.back().departureTime;
    return keyFrames.size() < 2 || tmpl.pathTime > 0;
}

const LocalMotionTransportTemplate* LocalTravelNetwork::motionTemplate(uint32_t entry) const {
    for (const auto& t : motionTemplates_) if (t.entry == entry) return &t;
    return nullptr;
}

bool LocalTravelNetwork::createMotionTransport(const LocalMotionTransportTemplate& tmpl, uint32_t instanceId, LocalMotionTransport& out) {
    if (tmpl.keyFrames.empty()) return false;
    out = LocalMotionTransport{};
    const auto& first = tmpl.keyFrames.front();
    out.entry = tmpl.entry; out.mapId = first.node.mapId; out.instanceId = instanceId;
    out.x = first.node.x; out.y = first.node.y; out.z = first.node.z; out.orientation = first.initialOrientation;
    out.currentFrame = 0; out.nextFrame = tmpl.keyFrames.size() > 1 ? 1 : 0;
    out.goState = !tmpl.canBeStopped ? 1 : 0; // GO_STATE_READY : GO_STATE_ACTIVE
    return true;
}

void LocalTravelNetwork::updateMotionTransport(const LocalMotionTransportTemplate& tmpl, LocalMotionTransport& t, uint32_t diff,
                                               std::vector<uint32_t>& events) {
    const auto& frames = tmpl.keyFrames;
    if (frames.size() <= 1 || !tmpl.pathTime || t.currentFrame >= frames.size() || t.nextFrame >= frames.size()) return;
    if (t.moving || !t.pendingStop) t.pathProgress += diff;
    const uint32_t timer = t.pathProgress % tmpl.pathTime;
    // Set current waypoint. Desired outcome: _currentFrame->DepartureTime < timer < _nextFrame->ArriveTime
    for (size_t guard = 0; guard <= 2 * frames.size() + 2; ++guard) {
        const auto& current = frames[t.currentFrame];
        if (timer >= current.arriveTime) {
            if (!t.triggeredArrival) {
                if (current.node.arrivalEvent) events.push_back(current.node.arrivalEvent);
                t.triggeredArrival = true;
            }
            if (timer < current.departureTime) {
                t.moving = false;
                if (t.pendingStop && t.goState != 1) {
                    t.goState = 1;
                    t.pathProgress = t.pathProgress / tmpl.pathTime * tmpl.pathTime + current.arriveTime;
                }
                break; // its a stop frame and we are waiting
            }
        }
        if (timer >= current.departureTime && !t.triggeredDeparture) {
            if (current.node.departureEvent) events.push_back(current.node.departureEvent);
            t.triggeredDeparture = true;
        }
        t.moving = true; // not waiting anymore
        if (tmpl.canBeStopped) t.goState = 0;
        if (timer >= current.departureTime && timer < current.nextArriveTime) break; // found current waypoint
        // MoveToNextWaypoint
        t.triggeredArrival = false; t.triggeredDeparture = false;
        t.currentFrame = t.nextFrame++;
        if (t.nextFrame == frames.size()) t.nextFrame = 0;
        // TeleportTransport: within the map, the hull is put on the next frame at once (an instance transport keeps one map).
        if (frames[t.currentFrame].teleport) {
            const auto& next = frames[t.nextFrame];
            t.mapId = next.node.mapId; t.x = next.node.x; t.y = next.node.y; t.z = next.node.z; t.orientation = next.initialOrientation;
        }
    }
    if (!t.moving) return;
    // CalculateSegmentPos
    const auto& frame = frames[t.currentFrame];
    const float now = float(timer) * 0.001f;
    const float timeSinceStop = frame.timeFrom + (now - (1.0f / 1000) * frame.departureTime);
    const float timeUntilStop = frame.timeTo - (now - (1.0f / 1000) * frame.departureTime);
    float segmentPos, dist;
    if (timeSinceStop < timeUntilStop) {
        if (timeSinceStop < tmpl.accelTime) dist = 0.5f * tmpl.accel * timeSinceStop * timeSinceStop;
        else dist = tmpl.accelDist + (timeSinceStop - tmpl.accelTime) * tmpl.speed;
        segmentPos = dist - frame.distSinceStop;
    } else {
        if (timeUntilStop < tmpl.accelTime) dist = 0.5f * tmpl.accel * timeUntilStop * timeUntilStop;
        else dist = tmpl.accelDist + (timeUntilStop - tmpl.accelTime) * tmpl.speed;
        segmentPos = frame.distUntilStop - dist;
    }
    if (!(frame.nextDistFromPrev > 0) || frame.spline < 0 || size_t(frame.spline) >= tmpl.splines.size()) return;
    const float u = segmentPos / frame.nextDistFromPrev;
    const auto& spline = tmpl.splines[size_t(frame.spline)];
    if (int(frame.index) < spline.lo || int(frame.index) >= spline.hi) return;
    float dx, dy, dz;
    spline.evaluate(int(frame.index), u, t.x, t.y, t.z);
    spline.derivative(int(frame.index), u, dx, dy, dz);
    t.orientation = normalizeOrientation(std::atan2(dy, dx) + kMotionPi);
}

LocalTransportState LocalTravelNetwork::motionTransportState(const LocalMotionTransport& t) {
    LocalTransportState s;
    s.entry = t.entry; s.mapId = t.mapId; s.instanceId = t.instanceId; s.x = t.x; s.y = t.y; s.z = t.z;
    // The world routes' heading is the path tangent (the client adds the hull model's bow offset); AzerothCore's
    // MotionTransport orientation is that tangent + pi.
    s.orientation = std::remainder(t.orientation - kMotionPi, (2 * kMotionPi));
    s.docked = !t.moving; s.segment = t.currentFrame;
    return s;
}

const LocalTaxiNode* LocalTravelNetwork::node(uint32_t id) const {
    const auto it = std::lower_bound(nodes_.begin(), nodes_.end(), id,
                                     [](const LocalTaxiNode& n, uint32_t v) { return n.id < v; });
    if (it == nodes_.end() || it->id != id) return nullptr;
    return &*it;
}

const LocalTaxiPath* LocalTravelNetwork::path(uint32_t id) const {
    const auto it = std::lower_bound(paths_.begin(), paths_.end(), id,
                                     [](const LocalTaxiPath& p, uint32_t v) { return p.id < v; });
    if (it == paths_.end() || it->id != id) return nullptr;
    return &*it;
}

const LocalTravelNetwork::PathGeometry* LocalTravelNetwork::geometryFor(uint32_t pathId) const {
    const auto it = std::lower_bound(geometry_.begin(), geometry_.end(), pathId,
                                     [](const PathGeometry& g, uint32_t v) { return g.pathId < v; });
    if (it == geometry_.end() || it->pathId != pathId) return nullptr;
    return &*it;
}

const std::vector<LocalTaxiWaypoint>& LocalTravelNetwork::waypoints(uint32_t pathId) const {
    static const std::vector<LocalTaxiWaypoint> kEmpty;
    const PathGeometry* geo = geometryFor(pathId);
    return geo ? geo->points : kEmpty;
}

const LocalTaxiPath* LocalTravelNetwork::directPath(uint32_t fromNode, uint32_t toNode) const {
    if (fromNode == 0 || toNode == 0 || fromNode == toNode) return nullptr;
    for (const auto& p : paths_) {
        if (p.fromNode == fromNode && p.toNode == toNode) return &p;
    }
    return nullptr;
}

float LocalTravelNetwork::pathLength(uint32_t pathId) const {
    const PathGeometry* geo = geometryFor(pathId);
    return geo ? geo->length : 0.0f;
}

bool LocalTravelNetwork::samplePath(uint32_t pathId, float distance, uint32_t& mapId,
                                    float& x, float& y, float& z, float& orientation) const {
    const PathGeometry* geo = geometryFor(pathId);
    if (!geo || geo->points.empty()) return false;

    if (geo->points.size() == 1 || geo->length <= 0.0f) {
        const auto& p = geo->points.front();
        mapId = p.mapId;
        x = p.x; y = p.y; z = p.z;
        orientation = 0.0f;
        return true;
    }

    distance = std::clamp(distance, 0.0f, geo->length);
    // First waypoint whose cumulative distance is at or past the sample.
    const auto it = std::lower_bound(geo->cumulative.begin(), geo->cumulative.end(), distance);
    size_t hi = static_cast<size_t>(it - geo->cumulative.begin());
    if (hi == 0) hi = 1;
    if (hi >= geo->points.size()) hi = geo->points.size() - 1;
    const size_t lo = hi - 1;

    const auto& a = geo->points[lo];
    const auto& b = geo->points[hi];
    const float span = geo->cumulative[hi] - geo->cumulative[lo];
    const float t = span > 0.0f ? (distance - geo->cumulative[lo]) / span : 0.0f;

    // Across a map seam the two endpoints are in different coordinate spaces,
    // so interpolating between them would place the traveller nowhere. Snap to
    // whichever side of the seam the sample falls on instead.
    if (a.mapId != b.mapId) {
        const auto& pick = t < 0.5f ? a : b;
        mapId = pick.mapId;
        x = pick.x; y = pick.y; z = pick.z;
        orientation = 0.0f;
        return true;
    }

    mapId = a.mapId;
    x = a.x + (b.x - a.x) * t;
    y = a.y + (b.y - a.y) * t;
    z = a.z + (b.z - a.z) * t;
    orientation = std::atan2(b.y - a.y, b.x - a.x);
    return true;
}

const LocalTaxiNode* LocalTravelNetwork::flightNodeAt(uint32_t mapId, float x, float y,
                                                      float z) const {
    const LocalTaxiNode* best = nullptr;
    float bestDistSq = FlightMasterRadius * FlightMasterRadius;
    for (const auto& n : nodes_) {
        if (n.mapId != mapId || !n.flightNode()) continue;
        const float dx = n.x - x, dy = n.y - y, dz = n.z - z;
        const float distSq = dx * dx + dy * dy + dz * dz;
        if (distSq <= bestDistSq) {
            bestDistSq = distSq;
            best = &n;
        }
    }
    return best;
}

std::vector<uint32_t> LocalTravelNetwork::destinationsFrom(
    uint32_t fromNode, const std::vector<uint32_t>& knownNodes) const {
    // every known node a chain of flyable paths through known nodes reaches.
    std::vector<uint32_t> result;
    if (fromNode == 0) return result;
    const auto known=[&](uint32_t id){return std::find(knownNodes.begin(),knownNodes.end(),id)!=knownNodes.end();};
    std::vector<uint32_t> frontier{fromNode}, seen{fromNode};
    while(!frontier.empty()) {
        const uint32_t at=frontier.back();frontier.pop_back();
        for (const auto& p : paths_) {
            if (p.fromNode != at || !known(p.toNode)) continue;
            // A route the client describes but has no waypoints for cannot be
            // flown, and offering it would sell a flight that goes nowhere.
            if (pathLength(p.id) <= 0.0f) continue;
            if (std::find(seen.begin(), seen.end(), p.toNode) != seen.end()) continue;
            seen.push_back(p.toNode);frontier.push_back(p.toNode);result.push_back(p.toNode);
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}

std::vector<const LocalTaxiPath*> LocalTravelNetwork::route(uint32_t fromNode, uint32_t toNode,
                                                            const std::vector<uint32_t>& knownNodes) const {
    // Dijkstra over the directed paths, weighted by their flown length, through known nodes only.
    std::vector<const LocalTaxiPath*> legs;
    if(!fromNode||!toNode||fromNode==toNode)return legs;
    const auto known=[&](uint32_t id){return std::find(knownNodes.begin(),knownNodes.end(),id)!=knownNodes.end();};
    if(!known(toNode))return legs;
    std::unordered_map<uint32_t,float> best;std::unordered_map<uint32_t,const LocalTaxiPath*> via;
    using Entry=std::pair<float,uint32_t>;
    std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>> open;
    best[fromNode]=0;open.push({0.f,fromNode});
    while(!open.empty()) {
        const auto [cost,at]=open.top();open.pop();
        if(cost>best[at])continue;
        if(at==toNode)break;
        for(const auto& p:paths_) {
            if(p.fromNode!=at||!known(p.toNode))continue;
            const float length=pathLength(p.id);
            if(length<=0.f)continue;
            const float next=cost+length;
            const auto it=best.find(p.toNode);
            if(it!=best.end()&&it->second<=next)continue;
            best[p.toNode]=next;via[p.toNode]=&p;open.push({next,p.toNode});
        }
    }
    if(!via.count(toNode))return legs;
    for(uint32_t at=toNode;at!=fromNode;) {
        const auto* p=via[at];legs.push_back(p);at=p->fromNode;
        if(legs.size()>kLocalMaxTaxiLegs)return {};
    }
    std::reverse(legs.begin(),legs.end());
    return legs;
}

bool LocalTravelNetwork::beginRoute(const std::vector<const LocalTaxiPath*>& legs,
                                    const std::vector<uint32_t>& legCosts, LocalFlightState& flight) const {
    if(legs.empty()||legs.size()>kLocalMaxTaxiLegs||legCosts.size()!=legs.size())return false;
    for(size_t i=0;i<legs.size();++i) {
        if(!legs[i]||pathLength(legs[i]->id)<=0.f||!node(legs[i]->toNode))return false;
        if(i&&legs[i]->fromNode!=legs[i-1]->toNode)return false; // ObjectMgr::GetTaxiPath(prevnode, lastnode)
    }
    if(!beginFlightPath(legs.front()->id,flight))return false;
    for(size_t i=1;i<legs.size();++i){flight.nextPaths.push_back(legs[i]->id);flight.nextCosts.push_back(legCosts[i]);}
    return true;
}

bool LocalTravelNetwork::beginFlight(uint32_t fromNode, uint32_t toNode,
                                     LocalFlightState& flight) const {
    const LocalTaxiPath* route = directPath(fromNode, toNode);
    if (!route) return false;
    const float length = pathLength(route->id);
    if (length <= 0.0f) return false;

    flight = LocalFlightState{};
    flight.active = true;
    flight.pathId = route->id;
    flight.destinationNode = toNode;
    flight.travelled = 0.0f;
    flight.totalLength = length;
    flight.speed = DefaultFlightSpeed;
    if(const auto* origin=node(fromNode)){flight.originMap=origin->mapId;flight.originX=origin->x;flight.originY=origin->y;flight.originZ=origin->z;}
    return true;
}

bool LocalTravelNetwork::beginFlightPath(uint32_t pathId, LocalFlightState& flight) const {
    const LocalTaxiPath* route = path(pathId);
    if (!route || !node(route->toNode)) return false;
    const float length = pathLength(route->id);
    if (length <= 0.0f) return false;
    flight = LocalFlightState{};
    flight.active = true;
    flight.pathId = route->id;
    flight.destinationNode = route->toNode;
    flight.travelled = 0.0f;
    flight.totalLength = length;
    flight.speed = DefaultFlightSpeed;
    if(const auto* origin=node(route->fromNode)){flight.originMap=origin->mapId;flight.originX=origin->x;flight.originY=origin->y;flight.originZ=origin->z;}
    return true;
}

bool LocalTravelNetwork::advanceFlight(LocalFlightState& flight, float seconds, uint32_t& mapId,
                                       float& x, float& y, float& z, float& orientation) const {
    if (!flight.active) return false;
    if(!loaded())return true;
    const auto* route=path(flight.pathId);
    const float length=pathLength(flight.pathId);
    if(!route || route->toNode!=flight.destinationNode || !node(flight.destinationNode) || length<=0 ||
       !std::isfinite(flight.travelled) || flight.travelled<0 ||
       std::abs(length-flight.totalLength)>0.1f || flight.travelled>length){
        mapId=flight.originMap;x=flight.originX;y=flight.originY;z=flight.originZ;orientation=flight.originOrientation;
        flight={};return false;
    }
    flight.speed=DefaultFlightSpeed;
    if (std::isfinite(seconds) && seconds > 0.0f) {
        flight.travelled += flight.speed * seconds;
    }

    const bool arrived = flight.travelled >= flight.totalLength;
    if (arrived) flight.travelled = flight.totalLength;

    if (!samplePath(flight.pathId, flight.travelled, mapId, x, y, z, orientation)) {
        // The path went away underneath the flight (a content reload). End it
        // rather than leaving the player suspended on a route that is gone.
        mapId=flight.originMap;x=flight.originX;y=flight.originY;z=flight.originZ;orientation=flight.originOrientation;
        flight = {};
        return false;
    }

    if (arrived && !flight.nextPaths.empty()) {
        // FlightPathMovementGenerator's path switch: at the end of a leg the next path of the destination tail
        // begins (Player::m_taxi.NextTaxiDestination) and its price falls due. The reference flies the joined legs as
        // one spline that cuts the corner at the shared node; here each leg is flown whole, end to start.
        const uint32_t nextPath=flight.nextPaths.front(), nextCost=flight.nextCosts.empty()?0u:flight.nextCosts.front();
        const auto* next=path(nextPath);const float nextLength=pathLength(nextPath);
        if(next&&next->fromNode==flight.destinationNode&&nextLength>0&&node(next->toNode)) {
            flight.nextPaths.erase(flight.nextPaths.begin());
            if(!flight.nextCosts.empty())flight.nextCosts.erase(flight.nextCosts.begin());
            flight.pathId=nextPath;flight.destinationNode=next->toNode;flight.travelled=0;flight.totalLength=nextLength;
            flight.chargePending+=nextCost;
            return true;
        }
        // A tail leg that no longer exists ends the flight at this node, as an unknown path ends one above.
        flight.nextPaths.clear();flight.nextCosts.clear();
    }
    if (arrived) {
        // Land exactly on the node, not on the last waypoint: those differ by
        // a few yards and the difference is what decides whether the player is
        // standing at the flight master on arrival.
        const LocalTaxiNode* dest = node(flight.destinationNode);
        if (dest) {
            mapId = dest->mapId;
            x = dest->x;
            y = dest->y;
            z = dest->z;
        }
        flight.active = false;
        return false;
    }
    return true;
}

void LocalTravelNetwork::flightEvents(uint32_t pathId, float from, float to, std::vector<uint32_t>& out) const {
    const PathGeometry* geo = geometryFor(pathId);
    if (!geo || geo->points.size() != geo->cumulative.size()) return;
    for (size_t i = 0; i < geo->points.size(); ++i) {
        const float at = geo->cumulative[i];
        if (!(at > from && at <= to)) continue;
        const auto& point = geo->points[i];
        if (point.arrivalEvent) out.push_back(point.arrivalEvent);
        if (point.departureEvent && i + 1 < geo->points.size()) out.push_back(point.departureEvent);
    }
}

std::vector<LocalTransportRoute> LocalTravelNetwork::builtinTransportRoutes() {
    // every AzerothCore `transports` row (TransportMgr::SpawnContinentTransports), with its
    // gameobject_template MO_TRANSPORT data: data0 the TaxiPath it sails, data1 moveSpeed, data2 accelRate,
    // data6 the crew's transport map. The client still supplies geometry and stop delays, and
    // setTransportRoutes rejects a path the client cannot sail instead of mapping it onto another route.
    // The earlier hand table had eleven of these twenty, three on a different TaxiPath than AzerothCore's.
    struct Row { uint32_t entry, displayId, pathId; float speed, accel; uint32_t crewMap; const char* name; };
    static constexpr Row kRows[] = {
#include "game/local_world_transports_generated.inc"
    };
    std::vector<LocalTransportRoute> routes;
    routes.reserve(std::size(kRows));
    for (const auto& r : kRows) {
        LocalTransportRoute route;
        route.entry=r.entry; route.displayId=r.displayId; route.pathId=r.pathId; route.name=r.name;
        route.speed=r.speed; route.acceleration=r.accel; route.crewMapId=r.crewMap;
        routes.push_back(std::move(route));
    }
    return routes;
}


// restored: the transport routes (setTransportRoutes, logClientTransportPaths, pathEndpointGap,
// buildTransportSchedule, sampleTransports) as they stood before 4.1487, whose taxi rewrite dropped these
// definitions while their declarations and callers stayed - the game no longer linked.
size_t LocalTravelNetwork::setTransportRoutes(const std::vector<LocalTransportRoute>& routes) {
    transports_.clear(); transportSchedules_.clear();
    for (const auto& route : routes) {
        TransportSchedule schedule;
        if (!route.entry || !route.displayId ||
            std::any_of(transports_.begin(), transports_.end(), [&](const auto& r){return r.entry == route.entry;}) ||
            !buildTransportSchedule(route, schedule)) {
            LOG_WARNING("[LOCAL_TRANSPORT] rejected entry=",route.entry," path=",route.pathId," name=",route.name);
            continue;
        }
        auto accepted=route; accepted.periodSeconds=static_cast<float>(schedule.duration);
        LOG_INFO("[LOCAL_TRANSPORT] directed loop entry=",route.entry," path=",route.pathId,
                 " seconds=",schedule.duration," spans=",schedule.spans.size()," dock waits=client DBC");
        transports_.push_back(std::move(accepted));
        transportSchedules_.push_back(std::move(schedule));
    }
    return transports_.size();
}

void LocalTravelNetwork::logClientTransportPaths() const {
    // Every taxi path whose two ends are both non-flight nodes. TaxiNodes.dbc
    // gives a flight node a mount display for at least one faction and a boat,
    // zeppelin or tram stop none, which is the same distinction the client
    // itself draws - so this is the client's own list of transport routes,
    // derived rather than assumed.
    //
    // It exists because the built-in route table carries taxi path ids taken
    // from an AzerothCore dump, and a wrong one silently yields no transport.
    // This prints what the player's own data actually says, including the dock
    // positions - which are the zeppelin towers and piers themselves - so the
    // table can be corrected against ground truth instead of guesswork.
    // The length alone was not enough to choose between two paths joining the
    // same two stops. The client's Orgrimmar-Grom'gol pair - 285 one way and
    // 301 the other - differ sixfold in length, and a length cannot say which
    // of them is the crossing and which is a stub. What can say it is the
    // geometry: a path that really runs between two stops begins at one of them
    // and ends at the other, and one that does not is not that route whatever
    // its TaxiPath row claims. So each candidate now also reports how many
    // waypoints it has, how many maps it touches, how far its first and last
    // waypoint sit from the two nodes it declares, and how long one leg would
    // take at the speed a transport actually moves - the last because a
    // nine-minute zeppelin is wrong on its face next to a ninety-second one.
    unsigned found = 0;
    for (const auto& path : paths_) {
        const LocalTaxiNode* from = node(path.fromNode);
        const LocalTaxiNode* to = node(path.toNode);
        if (!from || !to || from->flightNode() || to->flightNode()) continue;
        ++found;
        const PathGeometry* geo = geometryFor(path.id);
        const float length = pathLength(path.id);
        // Gap from each end of the geometry to the stop it claims. Measured only
        // when the two are on the same map: across a seam the coordinates are in
        // different spaces and a distance between them means nothing, so -1
        // reports "not comparable" rather than a number that looks like one.
        const auto gap = [](const LocalTaxiWaypoint* point, const LocalTaxiNode& stop) {
            if (!point || point->mapId != stop.mapId) return -1.0f;
            const float dx = point->x - stop.x, dy = point->y - stop.y, dz = point->z - stop.z;
            return std::sqrt(dx * dx + dy * dy + dz * dz);
        };
        const LocalTaxiWaypoint* first = geo && !geo->points.empty() ? &geo->points.front() : nullptr;
        const LocalTaxiWaypoint* last = geo && !geo->points.empty() ? &geo->points.back() : nullptr;
        unsigned seams = 0;
        if (geo) for (size_t i = 1; i < geo->points.size(); ++i)
            if (geo->points[i].mapId != geo->points[i - 1].mapId) ++seams;
        LOG_INFO("[LOCAL_TRANSPORT_SCAN] path=", path.id,
                 " length=", length,
                 " waypoints=", geo ? geo->points.size() : size_t(0),
                 " seams=", seams,
                 " legSeconds=", length / DefaultFlightSpeed,
                 " startGap=", gap(first, *from), " endGap=", gap(last, *to),
                 " from=\"", from->name, "\" map=", from->mapId,
                 " xyz=", from->x, ",", from->y, ",", from->z,
                 " to=\"", to->name, "\" map=", to->mapId,
                 " xyz=", to->x, ",", to->y, ",", to->z);
    }
    LOG_INFO("[LOCAL_TRANSPORT_SCAN] client describes ", found,
             " transport routes; the built-in table offers ", transports_.size());
}

float LocalTravelNetwork::pathEndpointGap(uint32_t pathId, uint32_t nodeId, bool pathStart) const {
    const PathGeometry* geo = geometryFor(pathId);
    const LocalTaxiNode* stop = node(nodeId);
    if (!geo || geo->points.empty() || !stop) return -1.0f;
    const LocalTaxiWaypoint& point = pathStart ? geo->points.front() : geo->points.back();
    // Across a map seam the two are in different coordinate spaces; subtracting
    // them would produce a number with no meaning, so say "cannot tell".
    if (point.mapId != stop->mapId) return -1.0f;
    const float dx = point.x - stop->x, dy = point.y - stop->y, dz = point.z - stop->z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

namespace {
// Symmetric acceleration / cruise / braking over the whole stop-to-stop leg,
// not separately at each spline knot. Distance is continuous at map seams.
double routeTimeAtDistance(double d,double length,double speed,double acceleration) {
    const double ramp=std::min(speed*speed/(2*acceleration),length*.5);
    const double peak=std::sqrt(2*acceleration*ramp), rampTime=peak/acceleration;
    const double duration=2*rampTime+(length-2*ramp)/std::max(peak,0.001);
    d=std::clamp(d,0.0,length);
    if (d<ramp) return std::sqrt(2*d/acceleration);
    if (d>length-ramp) return duration-std::sqrt(2*(length-d)/acceleration);
    return rampTime+(d-ramp)/std::max(peak,0.001);
}
double routeDistanceAtTime(double t,double length,double speed,double acceleration) {
    const double ramp=std::min(speed*speed/(2*acceleration),length*.5);
    const double peak=std::sqrt(2*acceleration*ramp), rampTime=peak/acceleration;
    const double duration=2*rampTime+(length-2*ramp)/std::max(peak,0.001);
    t=std::clamp(t,0.0,duration);
    if(t<rampTime) return .5*acceleration*t*t;
    if(t>duration-rampTime) return length-.5*acceleration*(duration-t)*(duration-t);
    return ramp+peak*(t-rampTime);
}
float cubic(float a,float b,float c,float d,float t) {
    return .5f*((2*b)+(-a+c)*t+(2*a-5*b+4*c-d)*t*t+(-a+3*b-3*c+d)*t*t*t);
}
float cubicDerivative(float a,float b,float c,float d,float t) {
    return .5f*((-a+c)+2*(2*a-5*b+4*c-d)*t+3*(-a+3*b-3*c+d)*t*t);
}
LocalTaxiWaypoint extrapolate(const LocalTaxiWaypoint& a,const LocalTaxiWaypoint& b) {
    auto p=a; p.x=2*a.x-b.x;p.y=2*a.y-b.y;p.z=2*a.z-b.z;return p;
}
}
bool LocalTravelNetwork::buildTransportSchedule(const LocalTransportRoute& route,TransportSchedule& out) const {
    const auto& raw=waypoints(route.pathId);
    if(raw.size()<2 || !std::isfinite(route.speed) || !std::isfinite(route.acceleration) ||
       route.speed<=0 || route.speed>100 || route.acceleration<=0 || route.acceleration>20) return false;
    struct Knot { LocalTaxiWaypoint p; bool jump=false; };
    std::vector<Knot> knots;
    const bool authored=std::any_of(raw.begin(),raw.end(),[](const auto& p){return p.flags || p.delaySeconds;});
    // Taxi transport paths contain exterior spline control nodes and pairs of
    // portal control nodes. Neither kind is a place a hull should sail through.
    const size_t begin=authored && !(raw.front().flags&2) && !raw.front().delaySeconds?1:0;
    const size_t end=raw.size()-(authored && !(raw.back().flags&2) && !raw.back().delaySeconds?1:0);
    bool skip=false;
    for(size_t i=begin;i<end;++i) {
        const auto& p=raw[i];
        if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)) return false;
        if(skip){skip=false;continue;}
        if((p.flags&1) || (i+1<end && p.mapId!=raw[i+1].mapId)) {
            if(!knots.empty())knots.back().jump=true;
            skip=true;continue;
        }
        knots.push_back({p,false});
    }
    if(knots.size()<2)return false;
    // The terminal-to-first transition closes the authored loop; it is never
    // a fabricated backwards return leg across an ocean or across a city.
    knots.back().jump=true;
    auto stop=[](const Knot& k){return (k.p.flags&2)!=0 || k.p.delaySeconds!=0;};
    const auto firstStop=std::find_if(knots.begin(),knots.end(),stop);
    const bool hasStops=firstStop!=knots.end();
    if(hasStops)std::rotate(knots.begin(),firstStop,knots.end());
    const size_t n=knots.size();
    std::vector<TransportSpan> curves(n);
    std::vector<float> length(n),fromStop(n),legLength(n);
    for(size_t i=0;i<n;++i) {
        auto& curve=curves[i];const size_t next=(i+1)%n,prev=(i+n-1)%n,after=(i+2)%n;
        curve.p1=knots[i].p;curve.p2=knots[next].p;
        if(knots[i].jump || curve.p1.mapId!=curve.p2.mapId)continue;
        curve.p0=knots[prev].jump?extrapolate(curve.p1,curve.p2):knots[prev].p;
        curve.p3=knots[next].jump?extrapolate(curve.p2,curve.p1):knots[after].p;
        auto last=curve.p1;
        for(size_t j=1;j<=16;++j) {
            const float u=float(j)/16;auto p=curve.p1;
            p.x=cubic(curve.p0.x,curve.p1.x,curve.p2.x,curve.p3.x,u);
            p.y=cubic(curve.p0.y,curve.p1.y,curve.p2.y,curve.p3.y,u);
            p.z=cubic(curve.p0.z,curve.p1.z,curve.p2.z,curve.p3.z,u);
            curve.arc[j]=curve.arc[j-1]+distance3(last,p);last=p;
        }
        length[i]=curve.arc[16];
        curve.heading=std::atan2(curve.p2.y-curve.p1.y,curve.p2.x-curve.p1.x);
    }
    if(hasStops)for(size_t i=0;i<n;++i)if(stop(knots[i])) {
        size_t j=i;float distance=0;
        do{fromStop[j]=distance;distance+=length[j];j=(j+1)%n;}while(j!=i&&!stop(knots[j]));
        size_t k=i;do{legLength[k]=distance;k=(k+1)%n;}while(k!=j);
    }
    out.entry=route.entry;out.speed=route.speed;out.acceleration=route.acceleration;
    double clock=0;
    for(size_t i=0;i<n;++i) {
        auto curve=curves[i];
        // Keep dock orientation aligned with the departure tangent. A zero
        // length knot inherits the first following geometric edge, not zero yaw.
        for(size_t j=0;j<n;++j)if(length[(i+j)%n]>0.001f){curve.heading=curves[(i+j)%n].heading;break;}
        if(knots[i].p.delaySeconds) {
            if(knots[i].p.delaySeconds>3600)return false;
            auto dock=curve;dock.p1=knots[i].p;dock.begin=clock;
            clock+=knots[i].p.delaySeconds;dock.end=clock;dock.docked=true;out.spans.push_back(dock);
        }
        if(length[i]<=0.001f)continue;
        curve.begin=clock;curve.distanceFromStop=fromStop[i];curve.legLength=legLength[i];curve.cruiseOnly=!hasStops;
        curve.legTime=hasStops?routeTimeAtDistance(fromStop[i],legLength[i],route.speed,route.acceleration):0;
        const double seconds=hasStops?
            routeTimeAtDistance(fromStop[i]+length[i],legLength[i],route.speed,route.acceleration)-curve.legTime:
            length[i]/route.speed;
        clock+=seconds;curve.end=clock;out.spans.push_back(curve);
    }
    out.duration=clock;
    return std::isfinite(clock)&&clock>0&&!out.spans.empty();
}
void LocalTravelNetwork::sampleTransports(double worldSeconds,std::vector<LocalTransportState>& out) const {
    out.clear();if(!std::isfinite(worldSeconds))return;
    out.reserve(transportSchedules_.size());
    for(const auto& schedule:transportSchedules_) {
        double phase=std::fmod(worldSeconds,schedule.duration);if(phase<0)phase+=schedule.duration;
        const auto it=std::upper_bound(schedule.spans.begin(),schedule.spans.end(),phase,
            [](double t,const TransportSpan& span){return t<span.end;});
        const auto& span=it==schedule.spans.end()?schedule.spans.back():*it;
        LocalTransportState state;state.entry=schedule.entry;state.mapId=span.p1.mapId;
        state.docked=span.docked;state.segment=span.p1.index;state.orientation=span.heading;
        state.x=span.p1.x;state.y=span.p1.y;state.z=span.p1.z;
        if(!span.docked) {
            const float distance=static_cast<float>(span.cruiseOnly?(phase-span.begin)*schedule.speed:
                routeDistanceAtTime(span.legTime+phase-span.begin,span.legLength,schedule.speed,schedule.acceleration)-span.distanceFromStop);
            const auto arc=std::lower_bound(span.arc,span.arc+17,distance);
            const int hi=std::clamp(int(arc-span.arc),1,16);
            const float delta=span.arc[hi]-span.arc[hi-1];
            const float u=(hi-1+(delta>0?std::clamp((distance-span.arc[hi-1])/delta,0.0f,1.0f):0))/16.0f;
            state.segmentFraction=u;
            state.x=cubic(span.p0.x,span.p1.x,span.p2.x,span.p3.x,u);
            state.y=cubic(span.p0.y,span.p1.y,span.p2.y,span.p3.y,u);
            state.z=cubic(span.p0.z,span.p1.z,span.p2.z,span.p3.z,u);
            const float dx=cubicDerivative(span.p0.x,span.p1.x,span.p2.x,span.p3.x,u);
            const float dy=cubicDerivative(span.p0.y,span.p1.y,span.p2.y,span.p3.y,u);
            if(dx*dx+dy*dy>0.000001f)state.orientation=std::atan2(dy,dx);
        }
        out.push_back(state);
    }
}

} // namespace wowee::game
