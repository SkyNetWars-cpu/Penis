#pragma once
#include "RoadNetwork.h"
#include "types.h"

namespace ac {

struct PhysicsStepResult {
    bool hardBraking;
    bool curbHit;
    float skidIntensity;
};

class VehiclePhysics {
public:
    PhysicsStepResult update(Vehicle& v, float dt, float throttleIn, float brakeIn, float steerIn,
                             SurfaceType surf, float weatherGrip, float simTime,
                             float tireUpg = 1.0f, float suspUpg = 1.0f, float relUpg = 1.0f) const;

    // Physically constrains a vehicle to the paved road/intersection/roundabout envelope
    bool constrainToRoad(Vehicle& v, const RoadNetwork& net, const RoadEdge* nextEdge) const;

    // Impulse + yaw-torque vehicle-to-vehicle collision response
    float resolveCollision(Vehicle& a, Vehicle& b) const;
};

} // namespace ac
