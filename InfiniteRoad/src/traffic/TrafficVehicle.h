#pragma once
#include "../Types.h"
#include "../core/Math.h"

namespace ir {

class TrafficVehicle {
public:
    static void configure(TrafficCar& car, uint16_t id, TrafficKind kind,
                          float startDist, int8_t direction, Rng& rng);
};

} // namespace ir
