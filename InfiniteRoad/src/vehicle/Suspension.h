#pragma once
#include "../Types.h"
#include "../world/WorldStreamer.h"

namespace ir {

class Suspension {
public:
    static constexpr float WHEEL_BASE   = 2.65f; // front-to-rear distance (m)
    static constexpr float TRACK_WIDTH  = 1.62f; // left-to-right distance (m)
    static constexpr float REST_LENGTH  = 0.42f; // neutral suspension travel (m)
    static constexpr float WHEEL_RADIUS = 0.34f; // tire radius (m)
    static constexpr float SPRING_K     = 26.0f; // normalized spring stiffness
    static constexpr float DAMP_C       = 6.4f;  // damping ratio factor

    void reset(VehicleState& v, float groundY) const;
    void update(VehicleState& v, const WorldStreamer& world, float dt,
                bool& outBumpTrigger) const;
};

} // namespace ir
