#pragma once
#include "NavigationSystem.h"
#include "types.h"
#include "MathUtil.h"

namespace ac {

class TrafficManager {
public:
    Vehicle vehicles[MAX_VEHICLES];
    int count = 0;

    void init(const RoadNetwork& net, const NavigationSystem& nav, float simTime, FastRng& rng);
    Vehicle& getTaxi() { return vehicles[0]; }
    const Vehicle& getTaxi() const { return vehicles[0]; }
    void assignNewRoute(Vehicle& v, const RoadNetwork& net, const NavigationSystem& nav,
                        float simTime, FastRng& rng, int forcedDest = -1) const;
    int findOrSpawnEmergency(VehicleKind kind, const RoadNetwork& net, const NavigationSystem& nav,
                             float simTime, FastRng& rng);
};

} // namespace ac
