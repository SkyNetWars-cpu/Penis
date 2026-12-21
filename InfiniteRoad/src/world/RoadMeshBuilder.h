#pragma once
#include "../Types.h"

namespace ir {

class RoadMeshBuilder {
public:
    // Computes segment AABB and validates continuous sample bounds for rendering/culling/physics
    void finalizeSegment(RoadSegment& seg) const;
};

} // namespace ir
