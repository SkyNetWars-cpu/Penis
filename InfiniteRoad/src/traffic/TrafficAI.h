#pragma once
#include "../Types.h"
#include "../world/WorldStreamer.h"

namespace ir {

class TrafficAI {
public:
    static void updateCar(TrafficCar& car, int selfIdx, TrafficCar* allCars, int count,
                          const VehicleState& player, float playerTripDist,
                          const WorldStreamer& world, float dt,
                          float playerLane = 1000.0f);
};

} // namespace ir
