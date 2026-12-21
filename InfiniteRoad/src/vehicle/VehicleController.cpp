#include "VehicleController.h"
#include "../core/Math.h"

namespace ir {

DriveInput VehicleController::computeInput(const VehicleState& v, const WorldStreamer& world,
                                           const TrafficCar* traffic, int trafficCount,
                                           float playerTripDist, bool autopilot,
                                           float analogSteer, float manualThrottle, float manualBrake,
                                           bool handbrake, float analogSens, float dt) {
    DriveInput out{0.0f, 0.0f, 0.0f, false};

    if (!autopilot) {
        out.steer = clampf(analogSteer * analogSens, -1.0f, 1.0f);
        out.throttle = clampf(manualThrottle, 0.0f, 1.0f);
        out.brake = clampf(manualBrake, 0.0f, 1.0f);
        out.handbrake = handbrake;
        smoothSteer_ = out.steer;
        return out;
    }

    // ---------- Smooth Look-Ahead Autopilot Bot ----------
    float absSpd = std::fabs(v.speed);
    float lookDist = clampf(24.0f + absSpd * 1.05f, 24.0f, 58.0f);
    RoadQueryResult rqNear = world.queryAtDistance(playerTripDist + 12.0f);
    RoadQueryResult rqMid  = world.queryAtDistance(playerTripDist + lookDist * 0.62f);
    RoadQueryResult rqFar  = world.queryAtDistance(playerTripDist + lookDist);
    RoadQueryResult rqCur  = world.queryClosest(v.pos);

    if (!rqNear.valid || !rqFar.valid) {
        out.throttle = 0.35f;
        return out;
    }

    // Default cruise lane: right lane
    float desiredLane = clampf(rqNear.halfWidth * 0.44f, 1.8f, 3.0f);

    // Avoid lane-blocking events in upcoming active segments
    for (int i = 0; i < world.getPoolSize(); ++i) {
        const RoadSegment* seg = world.getSegment(i);
        if (!seg || !seg->inUse || seg->state != SEG_ACTIVE || !seg->event.active) continue;
        float evDist = seg->cumulativeStartDist + seg->event.sPos - playerTripDist;
        if (evDist > -4.0f && evDist < 72.0f && seg->event.blocksLane) {
            if (seg->event.laneOff >= -0.4f) {
                desiredLane = -clampf(rqNear.halfWidth * 0.42f, 1.7f, 2.7f);
            } else {
                desiredLane = clampf(rqNear.halfWidth * 0.44f, 1.8f, 2.8f);
            }
        }
    }

    // Check slower same-direction traffic ahead for smooth lane change / speed match
    float speedLimit = 41.5f; // ~149 km/h on clear, predictable road
    bool leftLaneSafe = true;
    float nearestLeadGap = 1000.0f;
    float nearestOncomingGap = 1000.0f;
    float leadSpeed = speedLimit;
    if (traffic && trafficCount > 0) {
        for (int i = 0; i < trafficCount; ++i) {
            const TrafficCar& tc = traffic[i];
            if (!tc.active) continue;
            float dAhead = tc.distAlongRoad - playerTripDist;
            if (dAhead < 2.0f || dAhead > 60.0f) continue;

            if (tc.direction < 0 && dAhead < 58.0f) {
                leftLaneSafe = false;
                nearestOncomingGap = std::min(nearestOncomingGap, dAhead);
            }
            if (tc.direction > 0 && std::fabs(tc.laneOff - desiredLane) < 2.4f &&
                dAhead < nearestLeadGap) {
                nearestLeadGap = dAhead;
                leadSpeed = tc.speed;
            }
            // A vehicle already occupying the passing lane blocks an unsafe overtake.
            if (tc.direction > 0 && tc.laneOff < -0.6f && dAhead > -4.0f && dAhead < 34.0f)
                leftLaneSafe = false;
        }
    }

    if (desiredLane < 0.0f && !leftLaneSafe) {
        desiredLane = clampf(rqNear.halfWidth * 0.44f, 1.8f, 3.0f);
        if (nearestOncomingGap < 34.0f)
            speedLimit = std::min(speedLimit, 18.0f);
    }
    if (nearestLeadGap < 42.0f && leadSpeed < speedLimit - 1.0f) {
        if (leftLaneSafe) {
            desiredLane = -clampf(rqNear.halfWidth * 0.38f, 1.5f, 2.6f);
        } else if (nearestLeadGap < 25.0f) {
            speedLimit = std::min(speedLimit, std::max(0.0f, leadSpeed - 1.5f));
        }
    }
    smoothLaneTarget_ = lerpf(smoothLaneTarget_, desiredLane, clampf(dt * 3.6f, 0.0f, 1.0f));

    // Aim point combines right lane target along look-ahead Bezier sample
    Vec3 aim{
        rqFar.roadCenter.x + rqFar.right.x * smoothLaneTarget_,
        rqFar.roadY,
        rqFar.roadCenter.z + rqFar.right.z * smoothLaneTarget_
    };
    float desiredYaw = std::atan2(aim.x - v.pos.x, aim.z - v.pos.z);
    float yawErr = angleDiff(v.heading, desiredYaw);

    float rawSteer = clampf(yawErr * 1.95f, -1.0f, 1.0f);
    smoothSteer_ = lerpf(smoothSteer_, rawSteer, clampf(dt * 9.5f, 0.0f, 1.0f));
    out.steer = smoothSteer_;

    // Curvature-aware speed planning (slows gracefully into switchbacks, tunnels, wet curves)
    // Plan for the tightest bend in the look-ahead window, not just a fixed
    // curvature bucket. Braking distance lets the bot keep speed on straights
    // while slowing before (rather than inside) a bend.
    float maxCurv = 0.0f;
    float curveDistance = lookDist;
    const RoadQueryResult* samples[4] = {&rqCur, &rqNear, &rqMid, &rqFar};
    const float distances[4] = {0.0f, 12.0f, lookDist * 0.62f, lookDist};
    for (int i = 0; i < 4; ++i) {
        if (samples[i]->valid && std::fabs(samples[i]->curvature) > maxCurv) {
            maxCurv = std::fabs(samples[i]->curvature);
            curveDistance = distances[i];
        }
    }

    float grip = 1.0f;
    if (rqNear.surface == SURF_SNOW) grip = 0.52f;
    else if (rqNear.surface == SURF_GRAVEL) grip = 0.66f;
    else if (rqNear.surface == SURF_WET_ASPHALT) grip = 0.74f;
    else if (rqNear.surface == SURF_COBBLESTONE) grip = 0.84f;
    float targetSpd = speedLimit;
    if (maxCurv > 0.001f) {
        float cornerSpd = std::sqrt((9.81f * grip * 0.78f) / maxCurv);
        float brakingPlan = std::sqrt(cornerSpd * cornerSpd +
                                      2.0f * 5.8f * std::max(0.0f, curveDistance - 5.0f));
        targetSpd = std::min(targetSpd, brakingPlan);
    }

    if (rqNear.isTunnel || rqNear.isBridge) targetSpd = std::min(targetSpd, 29.0f);
    if (rqNear.surface == SURF_SNOW) targetSpd = std::min(targetSpd, 23.0f);
    else if (rqNear.surface == SURF_WET_ASPHALT || rqNear.surface == SURF_GRAVEL) {
        targetSpd = std::min(targetSpd, 30.0f);
    }

    float spdErr = targetSpd - v.speed;
    if (spdErr > 0.5f) {
        out.throttle = clampf(spdErr * 0.14f, 0.15f, 0.88f);
        out.brake = 0.0f;
    } else if (spdErr < -2.2f) {
        out.throttle = 0.0f;
        out.brake = clampf((-spdErr - 1.5f) * 0.12f, 0.10f, 0.78f);
    } else {
        out.throttle = 0.22f;
        out.brake = 0.0f;
    }

    return out;
}

} // namespace ir
