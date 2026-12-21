#pragma once
#include "NavigationSystem.h"
#include "TrafficRules.h"

namespace ac {

struct AIOutput {
    float throttle;
    float brake;
    float steer;
    bool blocked;
    bool reachedEnd;
    bool rerouted;
    bool wantsHonk;
};

class VehicleAI {
public:
    AIOutput compute(Vehicle& v, float dt, const RoadNetwork& net, const NavigationSystem& nav,
                     const Vehicle* allVehicles, const int* nearIdx, int nearCount,
                     const Pedestrian* peds, int pedCount,
                     float weatherSafety, float simTime,
                     float speedMult = 1.0f, const Vec2* pullOver = nullptr, bool forceStop = false) const;

private:
    TrafficRules rules_;
};

} // namespace ac
