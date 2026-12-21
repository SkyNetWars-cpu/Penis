#pragma once
#include "../Types.h"
#include "../world/WorldStreamer.h"
#include "VehiclePhysics.h"
#include "VehicleController.h"

namespace ir {

class Vehicle {
public:
    void reset(const Vec3& pos, float heading);
    void update(const WorldStreamer& world, const TrafficCar* traffic, int trafficCount,
                float& tripDist, bool autopilot, float analogSteer, float manualThrottle,
                float manualBrake, bool handbrake, float analogSens, float weatherGrip,
                bool headlightsOn, float dt, bool& outBump);

    void shiftOrigin(float dx, float dz);

    const VehicleState& getState() const { return state_; }
    VehicleState& mutableState() { return state_; }
    float getSurfaceGrip() const { return physics_.getLastSurfaceGrip(); }
    float getSignedLat() const { return physics_.getLastLateralLat(); }

    VehicleState state_{};

private:
    VehiclePhysics physics_;
    VehicleController controller_;
};

} // namespace ir
