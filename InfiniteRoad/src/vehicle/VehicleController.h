#pragma once
#include "../Types.h"
#include "../world/WorldStreamer.h"
#include "VehiclePhysics.h"

namespace ir {

class VehicleController {
public:
    DriveInput computeInput(const VehicleState& v, const WorldStreamer& world,
                            const TrafficCar* traffic, int trafficCount,
                            float playerTripDist, bool autopilot,
                            float analogSteer, float manualThrottle, float manualBrake,
                            bool handbrake, float analogSens, float dt);

private:
    float smoothLaneTarget_ = 2.4f;
    float smoothSteer_ = 0.0f;
};

} // namespace ir
