#include "Culling.h"
#include "../core/Math.h"

namespace ir {

void Culling::setCamera(const Vec3& pos, const Vec3& forward, float maxDist, float cosHalfFov) {
    camPos_ = pos;
    camFwd_ = vnorm({forward.x, 0.0f, forward.z});
    maxDist_ = maxDist;
    maxDistSq_ = maxDist * maxDist;
    cosHalfFov_ = cosHalfFov;
}

float Culling::distSqXZ(const Vec3& p) const {
    float dx = p.x - camPos_.x;
    float dz = p.z - camPos_.z;
    return dx * dx + dz * dz;
}

bool Culling::isSphereVisible(const Vec3& center, float radius) const {
    float dx = center.x - camPos_.x;
    float dz = center.z - camPos_.z;
    float d2 = dx * dx + dz * dz;
    float maxR = maxDist_ + radius;
    if (d2 > maxR * maxR) return false;
    if (d2 <= (radius + 14.0f) * (radius + 14.0f)) return true;

    float invD = 1.0f / std::sqrt(d2);
    float dot = (dx * camFwd_.x + dz * camFwd_.z) * invD;
    // Relax cone by apparent angular radius of sphere
    float sinPad = clampf(radius * invD, 0.0f, 0.85f);
    return dot >= (cosHalfFov_ - sinPad);
}

bool Culling::isAABBVisible(const Vec3& bmin, const Vec3& bmax) const {
    Vec3 center{0.5f * (bmin.x + bmax.x), 0.5f * (bmin.y + bmax.y), 0.5f * (bmin.z + bmax.z)};
    float rx = 0.5f * (bmax.x - bmin.x);
    float rz = 0.5f * (bmax.z - bmin.z);
    float radius = std::sqrt(rx * rx + rz * rz);
    return isSphereVisible(center, radius);
}

} // namespace ir
