#include "PedestrianManager.h"
#include "MathUtil.h"
#include <cmath>
#include <cstring>

namespace ac {

static bool hasApproachingVehicle(const Pedestrian& p, const Vehicle* vehicles, int vCount, float rad) {
    float r2 = rad * rad;
    for (int v = 0; v < vCount; ++v) {
        const Vehicle& veh = vehicles[v];
        if (!veh.active || veh.phys.speed < 18.0f) continue;
        float dx = p.x - veh.phys.x;
        float dy = p.y - veh.phys.y;
        if (dx * dx + dy * dy > r2) continue;
        float fx = std::cos(veh.phys.heading), fy = std::sin(veh.phys.heading);
        float fwd = dx * fx + dy * fy;
        float lat = std::fabs(-dx * fy + dy * fx);
        if (fwd > 0.0f && fwd < rad && lat < veh.width * 0.9f + 16.0f) {
            return true;
        }
    }
    return false;
}

// Physically separates pedestrian from every vehicle's oriented bounding box (OBB)
static void resolvePedVehicleOBB(Pedestrian& p, const Vehicle* vehicles, int vCount) {
    const float pad = 6.0f;
    for (int v = 0; v < vCount; ++v) {
        const Vehicle& veh = vehicles[v];
        if (!veh.active) continue;
        float dx = p.x - veh.phys.x;
        float dy = p.y - veh.phys.y;
        float maxR = veh.length * 0.65f + pad + 8.0f;
        if (dx * dx + dy * dy > maxR * maxR) continue;

        float c = std::cos(veh.phys.heading), s = std::sin(veh.phys.heading);
        float localX = dx * c + dy * s;     // along vehicle length
        float localY = -dx * s + dy * c;    // lateral across vehicle width

        float halfL = veh.length * 0.5f + pad;
        float halfW = veh.width * 0.5f + pad;
        if (std::fabs(localX) < halfL && std::fabs(localY) < halfW) {
            float penX = halfL - std::fabs(localX);
            float penY = halfW - std::fabs(localY);
            if (penY <= penX) {
                localY = (localY >= 0.0f) ? halfW : -halfW;
            } else {
                localX = (localX >= 0.0f) ? halfL : -halfL;
            }
            p.x = veh.phys.x + localX * c - localY * s;
            p.y = veh.phys.y + localX * s + localY * c;
        }
    }
}

void PedestrianManager::init(const CityGenerator& city, FastRng& rng) {
    static const uint32_t SHIRTS[8] = {
        abgr(226,232,240), abgr(185,28,28), abgr(29,78,216), abgr(202,138,4),
        abgr(15,118,110), abgr(109,40,217), abgr(194,65,12), abgr(71,85,105)
    };
    static const uint32_t HAIRS[4] = {
        abgr(28,25,23), abgr(69,26,3), abgr(120,53,15), abgr(161,98,7)
    };
    std::memset(peds, 0, sizeof(peds));
    for (int i = 0; i < MAX_PEDS; ++i) {
        Pedestrian& p = peds[i];
        p.id = static_cast<uint16_t>(i + 1);
        p.active = (i < 72);
        const Sidewalk& sw = city.sidewalks[i % city.sidewalkCount];
        p.x = sw.x + 12.0f + rng.next01() * (sw.w - 24.0f);
        p.y = sw.y + 12.0f;
        p.speed = rng.range(22.0f, 38.0f);
        p.shirtColor = SHIRTS[i % 8];
        p.hairColor = HAIRS[i % 4];
        p.hasBag = (rng.next01() < 0.32f);
        p.state = (rng.next01() < 0.16f) ? PS_STANDING_CAFE : PS_WALKING;
        p.waitTimer = rng.range(2.0f, 6.0f);
        p.crosswalkIdx = -1;
        pickSidewalkTarget(p, city, rng);
    }
}

void PedestrianManager::pickSidewalkTarget(Pedestrian& p, const CityGenerator& city, FastRng& rng) const {
    int best = 0;
    float bestD = 1e30f;
    for (int i = 0; i < city.sidewalkCount; ++i) {
        const Sidewalk& sw = city.sidewalks[i];
        float d = dist2f(p.x, p.y, sw.x + sw.w * 0.5f, sw.y + sw.h * 0.5f);
        if (d < bestD) { bestD = d; best = i; }
    }
    const Sidewalk& sw = city.sidewalks[best];
    int edge = rng.rangeInt(0, 3);
    float pad = 10.0f;
    if (edge == 0) { p.targetX = sw.x + pad + rng.next01() * (sw.w - 2 * pad); p.targetY = sw.y + pad; }
    else if (edge == 1) { p.targetX = sw.x + sw.w - pad; p.targetY = sw.y + pad + rng.next01() * (sw.h - 2 * pad); }
    else if (edge == 2) { p.targetX = sw.x + pad + rng.next01() * (sw.w - 2 * pad); p.targetY = sw.y + sw.h - pad; }
    else { p.targetX = sw.x + pad; p.targetY = sw.y + pad + rng.next01() * (sw.h - 2 * pad); }
}

int PedestrianManager::spawnPassengerPed(float x, float y, float tx, float ty, uint32_t shirt, uint32_t hair) {
    for (int i = MAX_PEDS - 1; i >= 0; --i) {
        if (!peds[i].active || !peds[i].isPassenger) {
            Pedestrian& p = peds[i];
            p.active = true;
            p.isPassenger = true;
            p.x = x; p.y = y;
            p.targetX = tx; p.targetY = ty;
            p.speed = 38.0f;
            p.shirtColor = shirt;
            p.hairColor = hair;
            p.hasBag = true;
            p.state = PS_HAILING_TAXI;
            p.lodZone = 0;
            return i;
        }
    }
    return -1;
}

void PedestrianManager::triggerBusCrowd(float x, float y, FastRng& rng, int count) {
    int spawned = 0;
    for (int i = 0; i < MAX_PEDS && spawned < count; ++i) {
        if (!peds[i].active) {
            Pedestrian& p = peds[i];
            p.active = true;
            p.isPassenger = false;
            p.x = x + rng.range(-18, 18);
            p.y = y + rng.range(-18, 18);
            p.targetX = p.x + rng.range(-50, 50);
            p.targetY = p.y + rng.range(-50, 50);
            p.state = PS_WALKING;
            p.lodZone = 0;
            spawned++;
        }
    }
}

void PedestrianManager::update(float dt, const CityGenerator& city, const Vehicle* vehicles, int vCount,
                               bool isRaining, float pedMult, FastRng& rng) {
    static const uint32_t UMB[6] = {
        abgr(220,38,38), abgr(37,99,235), abgr(13,148,136),
        abgr(202,138,4), abgr(79,70,229), abgr(241,245,249)
    };
    int targetActive = static_cast<int>(76.0f * pedMult);
    if (targetActive < 20) targetActive = 20;
    int curActive = 0;

    for (int i = 0; i < MAX_PEDS; ++i) {
        Pedestrian& p = peds[i];
        if (!p.active) continue;
        curActive++;

        if (isRaining && !p.hasUmbrella) { p.hasUmbrella = true; p.umbrellaColor = UMB[i % 6]; }
        else if (!isRaining && p.hasUmbrella && !p.isPassenger && rng.next01() < dt * 0.2f) p.hasUmbrella = false;

        if (p.isPassenger) {
            // Keep passenger bodies outside vehicles even during boarding/alighting approach
            resolvePedVehicleOBB(p, vehicles, vCount);
            continue;
        }
        if (p.lodZone >= 3) continue;

        if (p.state == PS_STANDING_CAFE || p.state == PS_WAITING_BUS) {
            p.waitTimer -= dt;
            if (p.waitTimer <= 0.0f) { p.state = PS_WALKING; pickSidewalkTarget(p, city, rng); }
            resolvePedVehicleOBB(p, vehicles, vCount);
            continue;
        }
        if (p.state == PS_DROPPED_ITEM) {
            p.waitTimer -= dt;
            if (p.waitTimer <= 0.0f) p.state = PS_CROSSING;
            resolvePedVehicleOBB(p, vehicles, vCount);
            continue;
        }
        if (p.state == PS_WAITING_CROSS) {
            bool green = (p.crosswalkIdx < 0 || city.network.isCrosswalkGreenForPed(p.crosswalkIdx));
            if (green && !hasApproachingVehicle(p, vehicles, vCount, 105.0f)) {
                p.state = (rng.next01() < 0.14f) ? PS_RUNNING_CROSS : PS_CROSSING;
            }
            resolvePedVehicleOBB(p, vehicles, vCount);
            continue;
        }

        float dx = p.targetX - p.x;
        float dy = p.targetY - p.y;
        float d = std::sqrt(dx * dx + dy * dy);
        if (d < 6.0f) {
            if (p.state == PS_CROSSING || p.state == PS_RUNNING_CROSS) {
                p.state = PS_WALKING;
                pickSidewalkTarget(p, city, rng);
            } else {
                float roll = rng.next01();
                if (roll < 0.16f) {
                    p.state = PS_STANDING_CAFE;
                    p.waitTimer = rng.range(3.5f, 8.5f);
                } else if (roll < 0.34f && city.network.crosswalkCount > 0) {
                    int bestCw = -1;
                    float bestD = 140.0f;
                    for (int c = 0; c < city.network.crosswalkCount; ++c) {
                        const Crosswalk& cw = city.network.crosswalks[c];
                        float cd = distf(cw.x1, cw.y1, p.x, p.y);
                        if (cd < bestD) { bestD = cd; bestCw = c; }
                    }
                    if (bestCw >= 0) {
                        const Crosswalk& cw = city.network.crosswalks[bestCw];
                        p.crosswalkIdx = bestCw;
                        p.targetX = cw.x2; p.targetY = cw.y2;
                        p.state = (city.network.isCrosswalkGreenForPed(bestCw) && !hasApproachingVehicle(p, vehicles, vCount, 105.0f))
                                    ? PS_CROSSING : PS_WAITING_CROSS;
                    } else pickSidewalkTarget(p, city, rng);
                } else pickSidewalkTarget(p, city, rng);
            }
            resolvePedVehicleOBB(p, vehicles, vCount);
            continue;
        }

        float spd = (p.state == PS_RUNNING_CROSS) ? (p.speed * 1.9f) : p.speed;
        p.vx = (dx / d) * spd;
        p.vy = (dy / d) * spd;

        // Soft vehicle avoidance: steer sideways / dash out of oncoming lane
        for (int v = 0; v < vCount; ++v) {
            const Vehicle& veh = vehicles[v];
            if (!veh.active) continue;
            float rx = p.x - veh.phys.x;
            float ry = p.y - veh.phys.y;
            float maxR = veh.length * 0.85f + 24.0f;
            if (rx * rx + ry * ry > maxR * maxR) continue;
            float c = std::cos(veh.phys.heading), s = std::sin(veh.phys.heading);
            float localX = rx * c + ry * s;
            float localY = -rx * s + ry * c;
            if (std::fabs(localX) < veh.length * 0.65f + 16.0f && std::fabs(localY) < veh.width * 0.65f + 14.0f) {
                float side = (localY >= 0.0f) ? 1.0f : -1.0f;
                p.vx += (-s * side) * 42.0f;
                p.vy += ( c * side) * 42.0f;
            }
        }

        p.heading = std::atan2(p.vy, p.vx);
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        p.walkCycle += dt * (spd * 0.28f);

        // Hard OBB push-out guarantees nobody ever passes through a vehicle
        resolvePedVehicleOBB(p, vehicles, vCount);
    }

    if (curActive < targetActive && rng.next01() < dt * 2.0f) {
        for (int i = 0; i < MAX_PEDS; ++i) {
            if (!peds[i].active) { peds[i].active = true; break; }
        }
    }
}

int PedestrianManager::getActiveCount() const {
    int c = 0;
    for (int i = 0; i < MAX_PEDS; ++i) if (peds[i].active) c++;
    return c;
}

} // namespace ac
