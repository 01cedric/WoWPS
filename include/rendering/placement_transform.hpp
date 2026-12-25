#pragma once

/// The model matrix a placement's position, rotation and scale become.
///
/// MDDF places doodads and MODF places buildings, and both store the same three
/// degrees of rotation the same way. The two renderers composed them into a
/// matrix separately, and that difference cost a long time to find: the
/// buildings were composed Z, Y, X and the doodads X, Y, Z, and with no pitch
/// and no roll every composition order is the same rotation. An upright tree or
/// a building on flat ground looks correct whichever order built it, so four
/// attempts to change the doodad order were each judged against evidence that
/// could not tell them apart, and each was reported worse.
///
/// Darkshore's bridges are the case that can say something - WMOs, crossing
/// ravines, with real pitch - and they were visibly askew. The tell that it was
/// the composition rather than a constant: a yaw offset of -10 degrees stood
/// the bridges up and put every building out, which is how an offset behaves
/// when it is standing in for something that varies with the placement's own
/// rotation. Both compose X, Y, Z now.
///
/// One function so the next person to change the order changes it for both, and
/// so that a difference between them is a failing test rather than a building
/// that looks fine until it is on a slope.

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

namespace wowee::rendering {

/// Translate, then rotate X, Y, Z, then scale uniformly.
///
/// `eulerRadians` is the placement's rotation already mapped into render axes.
/// The order is the whole point of this living in one place; see above.
inline glm::mat4 placementModelMatrix(const glm::vec3& position,
                                      const glm::vec3& eulerRadians,
                                      float scale) {
    glm::mat4 m(1.0f);
    m = glm::translate(m, position);
    m = glm::rotate(m, eulerRadians.x, glm::vec3(1.0f, 0.0f, 0.0f));
    m = glm::rotate(m, eulerRadians.y, glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::rotate(m, eulerRadians.z, glm::vec3(0.0f, 0.0f, 1.0f));
    m = glm::scale(m, glm::vec3(scale));
    return m;
}

/// P16 a server game object's whole rotation as placementModelMatrix's X, Y, Z angles.
///
/// `x, y, z, w` is gameobject.rotation0-3 (AzerothCore GameObject::m_localRotation, the quaternion
/// Object::BuildMovementUpdate packs for UPDATEFLAG_ROTATION). The server frame and the render frame are the same
/// axes (serverToCanonical and canonicalToRender each swap X and Y), so the quaternion's matrix is the placement's;
/// `yawOffset` is the model family's facing in the spawner (0 for an M2 game object, whose yaw is the server's
/// orientation; -pi/2 for a WMO one, drawn at the canonical yaw). Rx(a) Ry(b) Rz(c) has row 0 (cb cc, -cb sc, sb),
/// row 1 (.., .., -sa cb) and row 2 (.., .., ca cb). A yaw-only quaternion gives (0, 0, yaw + yawOffset).
inline glm::vec3 placementEulerFromRotation(float x, float y, float z, float w, float yawOffset) {
    const float n = std::sqrt(x * x + y * y + z * z + w * w);
    if (!(n > 1e-6f)) return glm::vec3(0.0f, 0.0f, yawOffset);
    x /= n; y /= n; z /= n; w /= n;
    // The quaternion's rotation matrix (r[row][col]), then the model offset about its own Z on the right:
    // M = R Rz(o) keeps column 2 and turns columns 0 / 1 by o.
    const float r00 = 1 - 2 * (y * y + z * z), r01 = 2 * (x * y - z * w), r02 = 2 * (x * z + y * w);
    const float r10 = 2 * (x * y + z * w), r11 = 1 - 2 * (x * x + z * z), r12 = 2 * (y * z - x * w);
    const float r20 = 2 * (x * z - y * w), r21 = 2 * (y * z + x * w), r22 = 1 - 2 * (x * x + y * y);
    const float co = std::cos(yawOffset), so = std::sin(yawOffset);
    const float m00 = r00 * co + r01 * so, m01 = r01 * co - r00 * so;
    const float m11 = r11 * co - r10 * so, m21 = r21 * co - r20 * so;
    const float b = std::asin(std::clamp(r02, -1.0f, 1.0f));
    if (std::abs(r02) > 0.99999f)  // pitch +-90 (gimbal lock): the remaining turn all about X, from column 1
        return glm::vec3(std::atan2(m21, m11), b, 0.0f);
    return glm::vec3(std::atan2(-r12, r22), b, std::atan2(-m01, m00));
}

}  // namespace wowee::rendering
