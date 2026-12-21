#include "TrafficAI.h"
#include "../core/Math.h"

namespace ir {

void TrafficAI::updateCar(TrafficCar& car, int selfIdx, TrafficCar* allCars, int count,
                          const VehicleState& player, float playerTripDist,
                          const WorldStreamer& world, float dt, float playerLane) {
    if (!car.active) return;

    float relToPlayer = car.distAlongRoad - playerTripDist;
    bool farMode = (std::fabs(relToPlayer) > 220.0f);

    if (car.siren) {
        car.sirenPhase = wrapAngle(car.sirenPhase + dt * 9.5f);
    }

    RoadQueryResult rq = world.queryAtDistance(car.distAlongRoad);
    if (!rq.valid) return;

    float desiredSpeed = car.targetSpeed * (0.94f + 0.12f * clampf(car.driverAggression, 0.0f, 1.0f));
    float baseLane = clampf(rq.halfWidth * 0.45f, 1.8f, 3.0f) * static_cast<float>(car.direction);
    car.targetLaneOff = baseLane;
    car.braking = false;
    bool yieldingToEmergency = false;

    // Emergency response remains active even for distant traffic, where the
    // cheaper far-field AI otherwise skips ordinary headway and passing logic.
    for (int j = 0; j < count; ++j) {
        if (j == selfIdx || !allCars[j].active) continue;
        const TrafficCar& other = allCars[j];
        if (!other.siren || other.kind != TK_EMERGENCY) continue;

        const float longitudinal = (other.distAlongRoad - car.distAlongRoad) *
                                   static_cast<float>(car.direction);
        const float lateral = std::fabs(other.laneOff - car.laneOff);
        const bool sameDirectionApproach = other.direction == car.direction &&
                                            longitudinal < -2.0f && longitudinal > -58.0f;
        const bool oncomingApproach = other.direction != car.direction &&
                                      longitudinal > -8.0f && longitudinal < 48.0f;
        if ((sameDirectionApproach && lateral < 4.8f) ||
            (oncomingApproach && lateral < 7.0f)) {
            yieldingToEmergency = true;
            break;
        }
    }

    if (farMode) {
        // Distant traffic still respects basic corner-speed limits; only the
        // expensive passing/player interaction planner is skipped.
        if (std::fabs(rq.curvature) > 0.020f) desiredSpeed = std::min(desiredSpeed, 14.0f);
        else if (std::fabs(rq.curvature) > 0.012f) desiredSpeed = std::min(desiredSpeed, 19.0f);

        // Keep distant traffic collision-safe without running the full near-field
        // planner: one linear pass handles following and brake-light anticipation.
        for (int j = 0; j < count; ++j) {
            if (j == selfIdx || !allCars[j].active) continue;
            const TrafficCar& other = allCars[j];
            if (other.direction != car.direction) continue;
            const float gap = (other.distAlongRoad - car.distAlongRoad) *
                              static_cast<float>(car.direction);
            if (gap <= 0.0f || gap >= 72.0f ||
                std::fabs(other.laneOff - car.laneOff) >= 2.2f) continue;

            const float closingSpeed = std::max(0.0f, car.speed - other.speed);
            const float minGap = 0.5f * (car.length + other.length) + 7.0f +
                                 car.speed * clampf(car.reactionTime, 0.55f, 1.60f);
            const float reactionGap = minGap + closingSpeed * 0.75f +
                                      (other.braking ? 9.0f : 0.0f);
            if (gap < reactionGap + 12.0f) {
                const float margin = other.braking ? 2.0f : 0.8f;
                desiredSpeed = std::min(desiredSpeed,
                    std::max(0.0f, other.speed - margin));
                if (gap < reactionGap) car.braking = true;
            }
        }
    }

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
            const float reactionTime = clampf(car.reactionTime, 0.55f, 1.60f);
            const float closingSpeed = std::max(0.0f, car.speed - other.speed);
            const float minGap = 0.5f * (car.length + other.length) + 7.0f +
                                 car.speed * reactionTime;
            const float reactionGap = minGap + closingSpeed * 0.75f +
                                      (other.braking ? 9.0f : 0.0f);
            if (gap > 0.0f && gap < reactionGap + 12.0f &&
                std::fabs(other.laneOff - car.laneOff) < 2.2f) {
                if (gap < reactionGap) {
                    blockedAhead = true;
                    const float speedMargin = other.braking ? 2.0f : 0.8f;
                    blockingSpd = std::min(blockingSpd,
                        std::max(0.0f, other.speed - speedMargin));
                    if (other.braking && gap < minGap + 12.0f) car.braking = true;
                } else {
                    desiredSpeed = std::min(desiredSpeed,
                        std::max(0.0f, other.speed - (other.braking ? 1.4f : 0.25f)));
                }
            }
        }

        // Player is another moving obstacle. Use road-relative coordinates so
        // this also works for oncoming traffic and on curved road segments.
        float playerGap = (playerTripDist - car.distAlongRoad) * static_cast<float>(car.direction);
        float playerLaneGap = std::fabs(playerLane - car.laneOff);
        if (playerGap > 0.0f && playerGap < 72.0f && playerLaneGap < 2.5f) {
            float closingSpeed = car.speed + (car.direction > 0 ? -player.speed : player.speed);
            float ttc = playerGap / std::max(1.0f, closingSpeed);
            if (car.direction > 0) {
                desiredSpeed = std::min(desiredSpeed, std::max(0.0f, player.speed - 1.2f));
                if (playerGap < 16.0f || ttc < 1.8f) car.braking = true;
            } else if (ttc < 3.8f) {
                // Oncoming car yields speed early if the player occupies its lane.
                desiredSpeed = std::min(desiredSpeed, std::max(5.0f, car.speed - 7.0f));
                car.braking = true;
            }
        }

        // Evaluate the passing lane every frame. A pass is cancelled immediately
        // if an oncoming vehicle or another car enters the required safety envelope.
        const float passLane = -baseLane * 0.82f;
        bool passLaneClear = !rq.isBridge && !rq.isTunnel && std::fabs(rq.curvature) < 0.018f;
        float nearestPassThreat = 1000.0f;
        for (int j = 0; j < count; ++j) {
            if (j == selfIdx || !allCars[j].active) continue;
            const TrafficCar& other = allCars[j];
            float longitudinal = (other.distAlongRoad - car.distAlongRoad) *
                                 static_cast<float>(car.direction);
            float lateral = std::fabs(other.laneOff - passLane);
            if (other.direction != car.direction) {
                if (longitudinal > -12.0f && longitudinal < 115.0f && lateral < 3.0f) {
                    passLaneClear = false;
                    nearestPassThreat = std::min(nearestPassThreat, longitudinal);
                }
            } else if (longitudinal > -12.0f && longitudinal < 42.0f && lateral < 2.6f) {
                passLaneClear = false;
                nearestPassThreat = std::min(nearestPassThreat, longitudinal);
            }
        }

        if (car.kind != TK_TRUCK && car.kind != TK_BUS &&
            car.driverAggression > 0.38f && blockedAhead &&
            car.overtakeTimer <= 0.0f && passLaneClear) {
            car.overtakeTimer = 2.2f;
        }

        if (car.overtakeTimer > 0.0f) {
            if (passLaneClear) {
                car.targetLaneOff = passLane;
                if (blockedAhead) {
                    car.overtakeTimer = std::max(car.overtakeTimer, 0.25f);
                } else {
                    car.overtakeTimer = std::max(0.0f, car.overtakeTimer - dt);
                    if (car.overtakeTimer <= 0.0f)
                        car.targetLaneOff = baseLane;
                }
            } else {
                // Abort the manoeuvre instead of staying in the oncoming lane.
                car.overtakeTimer = 0.0f;
                car.targetLaneOff = baseLane;
                if (nearestPassThreat < 34.0f) {
                    desiredSpeed = std::min(desiredSpeed, std::max(0.0f, blockingSpd));
                    car.braking = true;
                }
            }
        } else if (blockedAhead) {
            desiredSpeed = std::min(desiredSpeed, blockingSpd);
            car.braking = (desiredSpeed < car.speed - 1.0f);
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

    if (yieldingToEmergency) {
        const float shoulderOffset = std::min(rq.halfWidth * 0.72f, 3.8f) *
                                     static_cast<float>(car.direction);
        car.targetLaneOff = shoulderOffset;
        desiredSpeed = std::min(desiredSpeed, car.targetSpeed * 0.62f);
        car.braking = car.speed > desiredSpeed + 0.8f;
        // Cancel a pass rather than weaving while an emergency vehicle approaches.
        car.overtakeTimer = 0.0f;
    }

    const float speedBeforeAdjustment = car.speed;
    float accel = (desiredSpeed > car.speed) ? 5.2f : 8.4f;
    if (car.speed < desiredSpeed) car.speed = std::min(desiredSpeed, car.speed + accel * dt);
    else car.speed = std::max(desiredSpeed, car.speed - accel * dt);
    if (car.speed < desiredSpeed - 1.5f) {
        // accelerating
    } else if (car.speed > desiredSpeed + 1.5f) {
        car.braking = true;
    }
    // Preserve brake-light state even when one frame of deceleration has not
    // yet accumulated a 1.5 m/s speed error.
    if (desiredSpeed < speedBeforeAdjustment - 0.25f) car.braking = true;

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
