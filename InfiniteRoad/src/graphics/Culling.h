#pragma once
#include "../Types.h"

namespace ir {

class Culling {
public:
    void setCamera(const Vec3& pos, const Vec3& forward, float maxDist, float cosHalfFov);
    bool isSphereVisible(const Vec3& center, float radius) const;
    bool isAABBVisible(const Vec3& bmin, const Vec3& bmax) const;
    float distSqXZ(const Vec3& p) const;

private:
    Vec3 camPos_{0.0f, 0.0f, 0.0f};
    Vec3 camFwd_{0.0f, 0.0f, 1.0f};
    float maxDist_ = 360.0f;
    float maxDistSq_ = 360.0f * 360.0f;
    float cosHalfFov_ = 0.25f;
};

} // namespace ir
