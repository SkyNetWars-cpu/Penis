#include "TrafficManager.h"
#include "TrafficVehicle.h"
#include "TrafficAI.h"

namespace ir {

void TrafficManager::init(uint32_t seed) {
    rng_ = Rng(seed ^ 0x51F2A3B7u);
    nextId_ = 1;
    hornCooldown_ = 0.0f;
    for (int i = 0; i < MAX_TRAFFIC; ++i) {
        cars_[i] = TrafficCar{};
    }
}

TrafficKind TrafficManager::pickKind(BiomeId biome) {
    float r = rng_.next01();
    if (biome == BIOME_INDUSTRIAL) {
        if (r < 0.36f) return TK_TRUCK;
        if (r < 0.62f) return TK_VAN;
        if (r < 0.86f) return TK_CAR;
        return TK_EMERGENCY;
    }
    if (biome == BIOME_SUBURB || biome == BIOME_VILLAGE) {
        if (r < 0.38f) return TK_CAR;
        if (r < 0.56f) return TK_TAXI;
        if (r < 0.72f) return TK_BUS;
        if (r < 0.88f) return TK_VAN;
        return TK_EMERGENCY;
    }
    if (r < 0.44f) return TK_CAR;
    if (r < 0.56f) return TK_TAXI;
    if (r < 0.72f) return TK_TRUCK;
    if (r < 0.84f) return TK_VAN;
    if (r < 0.93f) return TK_BUS;
    return TK_EMERGENCY;
}

void TrafficManager::respawnCar(TrafficCar& car, float playerTripDist,
                                const WorldStreamer& world, bool ahead) {
    int8_t dir = (rng_.next01() < 0.54f) ? 1 : -1;
    float dist = ahead ? (playerTripDist + rng_.range(95.0f, 520.0f))
                       : (playerTripDist - rng_.range(45.0f, 110.0f));
    RoadQueryResult rq = world.queryAtDistance(dist);
    if (!rq.valid) return;

    // Avoid spawning overlapping another vehicle in same lane
    for (int i = 0; i < MAX_TRAFFIC; ++i) {
        if (!cars_[i].active) continue;
        if (cars_[i].direction == dir && std::fabs(cars_[i].distAlongRoad - dist) < 28.0f) {
            dist += 32.0f;
        }
    }

    TrafficVehicle::configure(car, nextId_++, pickKind(rq.biome), dist, dir, rng_);
    RoadQueryResult fq = world.queryAtDistance(car.distAlongRoad);
    if (fq.valid) {
        car.laneOff = clampf(fq.halfWidth * 0.45f, 1.8f, 3.0f) * static_cast<float>(dir);
        car.targetLaneOff = car.laneOff;
        car.pos = {fq.roadCenter.x + fq.right.x * car.laneOff, fq.roadY,
                   fq.roadCenter.z + fq.right.z * car.laneOff};
        float roadYaw = std::atan2(fq.tangent.x, fq.tangent.z);
        car.heading = (dir > 0) ? roadYaw : wrapAngle(roadYaw + PI_F);
    }
}

void TrafficManager::update(VehicleState& player, float playerTripDist,
                            const WorldStreamer& world, float dt,
                            float& outPassbyVol, float& outSirenVol, bool& outHorn) {
    outPassbyVol = 0.0f;
    outSirenVol = 0.0f;
    outHorn = false;
    if (hornCooldown_ > 0.0f) hornCooldown_ -= dt;

    // Biome-aware density cap (stays well inside PSP CPU budget)
    BiomeId b = world.getCurrentBiome();
    int desiredActive = 9;
    if (b == BIOME_SUBURB || b == BIOME_INDUSTRIAL || b == BIOME_VILLAGE) desiredActive = 13;
    else if (b == BIOME_ABANDONED || b == BIOME_SEMI_DESERT || b == BIOME_MOUNTAINS) desiredActive = 6;

    int active = 0;
    for (int i = 0; i < MAX_TRAFFIC; ++i) {
        if (!cars_[i].active) {
            if (active < desiredActive) {
                respawnCar(cars_[i], playerTripDist, world, true);
                if (cars_[i].active) active++;
            }
            continue;
        }

        TrafficAI::updateCar(cars_[i], i, cars_, MAX_TRAFFIC, player, playerTripDist, world, dt);

        // Recycle cars too far behind or far ahead of player
        float rel = cars_[i].distAlongRoad - playerTripDist;
        if (rel < -130.0f || rel > 680.0f) {
            cars_[i].active = false;
            continue;
        }
        active++;

        // Audio proximity cues + soft player-traffic bump separation
        float dSq = vlenSqXZ(cars_[i].pos, player.pos);
        if (dSq < 60.0f * 60.0f) {
            float d = std::sqrt(dSq);
            float relSpd = std::fabs(player.speed - cars_[i].speed * static_cast<float>(cars_[i].direction));
            if (d < 22.0f && relSpd > 6.0f) {
                float pVol = (1.0f - d / 22.0f) * clampf(relSpd / 28.0f, 0.0f, 1.0f);
                if (pVol > outPassbyVol) outPassbyVol = pVol;
            }
            if (cars_[i].siren) {
                float sVol = clampf(1.0f - d / 60.0f, 0.0f, 1.0f);
                if (sVol > outSirenVol) outSirenVol = sVol;
            }

            // Simple oriented-ish bounding separation so player never ghosts through traffic
            float minSepX = 0.5f * (1.85f + cars_[i].width);
            float minSepZ = 0.5f * (4.1f + cars_[i].length);
            float dx = player.pos.x - cars_[i].pos.x;
            float dz = player.pos.z - cars_[i].pos.z;
            if (std::fabs(dx) < minSepX && std::fabs(dz) < minSepZ) {
                float pushX = (dx >= 0.0f) ? (minSepX - dx) : (-minSepX - dx);
                float pushZ = (dz >= 0.0f) ? (minSepZ - dz) : (-minSepZ - dz);
                if (std::fabs(pushX) < std::fabs(pushZ)) {
                    player.pos.x += pushX * 0.65f;
                } else {
                    player.pos.z += pushZ * 0.65f;
                    player.speed *= 0.80f;
                }
                player.damage = clampf(player.damage + clampf(relSpd * 0.14f, 0.2f, 4.5f), 0.0f, 100.0f);
                if (hornCooldown_ <= 0.0f) {
                    outHorn = true;
                    hornCooldown_ = 2.5f;
                }
            }
        }
    }
}

void TrafficManager::shiftOrigin(float dx, float dz) {
    for (int i = 0; i < MAX_TRAFFIC; ++i) {
        if (cars_[i].active) {
            cars_[i].pos.x -= dx;
            cars_[i].pos.z -= dz;
        }
    }
}

int TrafficManager::getActiveCount() const {
    int c = 0;
    for (int i = 0; i < MAX_TRAFFIC; ++i) {
        if (cars_[i].active) c++;
    }
    return c;
}

} // namespace ir
