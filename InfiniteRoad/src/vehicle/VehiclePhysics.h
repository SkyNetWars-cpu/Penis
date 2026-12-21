#pragma once
#include "../Types.h"
#include "../world/WorldStreamer.h"
#include "Suspension.h"

namespace ir {

struct DriveInput {
    float steer;    // -1 (left) .. +1 (right)
    float throttle; // 0..1
    float brake;    // 0..1
    bool handbrake;
};

class VehiclePhysics {
public:
    void reset(VehicleState& v, const Vec3& pos, float heading);
    void step(VehicleState& v, const DriveInput& in, const WorldStreamer& world,
              float weatherGrip, float dt, float& outTripDist, bool& outBump);

    float getLastSurfaceGrip() const { return lastGrip_; }
    float getLastLateralLat() const { return lastSignedLat_; }

private:
    Suspension suspension_;
    float lastGrip_ = 1.0f;
    float lastSignedLat_ = 0.0f;

    float surfaceGripFactor(SurfaceKind s) const;
    void updateGearbox(VehicleState& v, float dt) const;
};

} // namespace ir
