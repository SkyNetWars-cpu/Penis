#pragma once
#include "NavigationSystem.h"
#include "PedestrianManager.h"
#include "TrafficManager.h"
#include "types.h"

namespace ac {

class EventSystem {
public:
    CityEvent events[MAX_EVENTS];
    float spawnTimer = 14.0f;

    void init();
    bool update(float dt, float simTime, RoadNetwork& net, TrafficManager& traffic,
                const NavigationSystem& nav, PedestrianManager& peds, FastRng& rng, CityEvent& outSpawned);
    bool trigger(EventKind kind, float simTime, RoadNetwork& net, TrafficManager& traffic,
                 const NavigationSystem& nav, PedestrianManager& peds, FastRng& rng, CityEvent& outSpawned);
    const CityEvent* getFocusEvent() const;
    int getActiveCount() const;
};

} // namespace ac
