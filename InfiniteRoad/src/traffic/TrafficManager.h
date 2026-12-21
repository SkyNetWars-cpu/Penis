#pragma once
#include "../Types.h"
#include "../core/Math.h"
#include "../world/WorldStreamer.h"

namespace ir {

class TrafficManager {
public:
    void init(uint32_t seed);
    void update(VehicleState& player, float playerTripDist, const WorldStreamer& world,
                float dt, float& outPassbyVol, float& outSirenVol, bool& outHorn);
    void shiftOrigin(float dx, float dz);

    const TrafficCar* getCars() const { return cars_; }
    int getCapacity() const { return MAX_TRAFFIC; }
    int getActiveCount() const;

    TrafficCar cars_[MAX_TRAFFIC]{};

private:
    Rng rng_;
    uint16_t nextId_ = 1;
    float hornCooldown_ = 0.0f;
    float collisionCooldown_ = 0.0f;

    TrafficKind pickKind(BiomeId biome);
    void respawnCar(TrafficCar& car, float playerTripDist, const WorldStreamer& world, bool ahead);
};

} // namespace ir
