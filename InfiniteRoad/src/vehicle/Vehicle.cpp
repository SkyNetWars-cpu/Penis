#include "Vehicle.h"

namespace ir {

void Vehicle::reset(const Vec3& pos, float heading) {
    physics_.reset(state_, pos, heading);
}

void Vehicle::update(const WorldStreamer& world, const TrafficCar* traffic, int trafficCount,
                     float& tripDist, bool autopilot, float analogSteer, float manualThrottle,
                     float manualBrake, bool handbrake, float analogSens, float weatherGrip,
                     bool headlightsOn, float dt, bool& outBump) {
    DriveInput in = controller_.computeInput(
        state_, world, traffic, trafficCount, tripDist,
        autopilot, analogSteer, manualThrottle, manualBrake, handbrake, analogSens, dt
    );
    state_.lightsOn = headlightsOn;
    physics_.step(state_, in, world, weatherGrip, dt, tripDist, outBump);
}

void Vehicle::shiftOrigin(float dx, float dz) {
    state_.pos.x -= dx;
    state_.pos.z -= dz;
}

} // namespace ir
