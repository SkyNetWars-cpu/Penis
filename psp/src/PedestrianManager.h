#pragma once
#include "CityGenerator.h"
#include "types.h"

namespace ac {

class PedestrianManager {
public:
    Pedestrian peds[MAX_PEDS];

    void init(const CityGenerator& city, FastRng& rng);
    int spawnPassengerPed(float x, float y, float tx, float ty, uint32_t shirt, uint32_t hair);
    void triggerBusCrowd(float x, float y, FastRng& rng, int count = 4);
    void update(float dt, const CityGenerator& city, const Vehicle* vehicles, int vCount,
                bool isRaining, float pedMult, FastRng& rng);
    int getActiveCount() const;

private:
    void pickSidewalkTarget(Pedestrian& p, const CityGenerator& city, FastRng& rng) const;
};

} // namespace ac
