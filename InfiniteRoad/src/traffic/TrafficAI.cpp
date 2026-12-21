#include "TrafficAI.h"
#include "../core/Math.h"

namespace ir {

void TrafficAI::updateCar(TrafficCar& car, int selfIdx, TrafficCar* allCars, int count,
                          const VehicleState& player, float playerTripDist,
                          const WorldStreamer& world, float dt) {
    if (!car.active) return;

    float relToPlayer = car.distAlongRoad - playerTripDist;
    bool farMode = (std::fabs(relToPlayer) > 220.0f);

    if (car.siren) {
        car.sirenPhase = wrapAngle(car.sirenPhase + dt * 9.5f);
    }

    RoadQueryResult rq = world.queryAtDistance(car.distAlongRoad);
    if (!rq.valid) return;

    float desiredSpeed = car.targetSpeed;
    float baseLane = clampf(rq.halfWidth * 0.45f, 1.8f, 3.0f) * static_cast<float>(car.direction);
    car.targetLaneOff = baseLane;
    car.braking = false;

    if (!farMode) {
        // Curvature slowdown
        if (std::fabs(rq.curvature) > 0.020f) desiredSpeed = std::min(desiredSpeed, 11.5f);
        else if (std::fabs(rq.curvature) > 0.012f) desiredSpeed = std::min(desiredSpeed, 16.5f);

        // Maintain safe headway behind other traffic moving the same direction
        bool blockedAhead = false;
        float blockingSpd = desiredSpeed;
        for (int j = 0; j < count; ++j) {
            if (j == selfIdx || !allCars[j].active) continue;
            const TrafficCar& other = allCars[j];
            if (other.direction != car.direction) continue;

            float gap = (other.distAlongRoad - car.distAlongRoad) * static_cast<float>(car.direction);
            float minGap = 0.5f * (car.length + other.length) + 12.0f;
            if (gap > 0.0f && gap < minGap + 18.0f && std::fabs(other.laneOff - car.laneOff) < 2.2f) {
                if (gap < minGap) {
                    blockedAhead = true;
                    blockingSpd = std::min(blockingSpd, other.speed * 0.90f);
                } else {
                    desiredSpeed = std::min(desiredSpeed, other.speed);
                }
            }
        }

        // Player headway check for same-direction traffic behind player
        if (car.direction > 0) {
            float gapPlayer = playerTripDist - car.distAlongRoad;
            if (gapPlayer > 1.0f && gapPlayer < 26.0f && std::fabs(car.pos.x - player.pos.x) < 3.4f) {
                desiredSpeed = std::min(desiredSpeed, std::max(0.0f, player.speed - 1.5f));
                if (gapPlayer < 13.0f) car.braking = true;
            }
        }

        // Safe overtaking for faster same-direction vehicles if oncoming lane is clear
        if (blockedAhead && car.direction > 0 && car.kind != TK_TRUCK && car.kind != TK_BUS) {
            bool oncomingClear = true;
            for (int j = 0; j < count; ++j) {
                if (!allCars[j].active || allCars[j].direction >= 0) continue;
                float d = allCars[j].distAlongRoad - car.distAlongRoad;
                if (d > -10.0f && d < 95.0f) { oncomingClear = false; break; }
            }
            if (oncomingClear && !rq.isBridge && !rq.isTunnel) {
                car.targetLaneOff = -baseLane * 0.82f;
                car.overtakeTimer = 2.6f;
            } else {
                desiredSpeed = std::min(desiredSpeed, blockingSpd);
                car.braking = (desiredSpeed < car.speed - 1.0f);
            }
        }

        if (car.overtakeTimer > 0.0f) {
            car.overtakeTimer -= dt;
            if (car.overtakeTimer > 0.0f) {
                car.targetLaneOff = -baseLane * 0.82f;
            }
        }

        // Avoid blocking road events softly
        for (int i = 0; i < world.getPoolSize(); ++i) {
            const RoadSegment* seg = world.getSegment(i);
            if (!seg || !seg->inUse || seg->state != SEG_ACTIVE || !seg->event.active || !seg->event.blocksLane) continue;
            float d = (seg->cumulativeStartDist + seg->event.sPos - car.distAlongRoad) * static_cast<float>(car.direction);
            if (d > 0.0f && d < 42.0f && std::fabs(seg->event.laneOff - car.targetLaneOff) < 2.1f) {
                desiredSpeed = std::min(desiredSpeed, 8.0f);
                car.braking = true;
                car.targetLaneOff = (seg->event.laneOff >= 0.0f) ? -std::fabs(baseLane) * 0.85f : std::fabs(baseLane) * 0.85f;
            }
        }
    }

    float accel = (desiredSpeed > car.speed) ? 5.2f : 8.4f;
    if (car.speed < desiredSpeed) car.speed = std::min(desiredSpeed, car.speed + accel * dt);
    else car.speed = std::max(desiredSpeed, car.speed - accel * dt);
    if (car.speed < desiredSpeed - 1.5f) {
        // accelerating
    } else if (car.speed > desiredSpeed + 1.5f) {
        car.braking = true;
    }

    car.laneOff = lerpf(car.laneOff, car.targetLaneOff, clampf(dt * (farMode ? 5.0f : 3.2f), 0.0f, 1.0f));
    car.distAlongRoad += car.speed * static_cast<float>(car.direction) * dt;

    // Place vehicle cleanly onto exact road spline
    RoadQueryResult nq = world.queryAtDistance(car.distAlongRoad);
    if (nq.valid) {
        car.pos.x = nq.roadCenter.x + nq.right.x * car.laneOff;
        car.pos.y = nq.roadY;
        car.pos.z = nq.roadCenter.z + nq.right.z * car.laneOff;
        float roadYaw = std::atan2(nq.tangent.x, nq.tangent.z);
        car.heading = (car.direction > 0) ? roadYaw : wrapAngle(roadYaw + PI_F);
    }
}

} // namespace ir
