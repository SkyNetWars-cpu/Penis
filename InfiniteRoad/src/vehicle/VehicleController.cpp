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
    float lookDist = clampf(16.0f + absSpd * 0.92f, 16.0f, 44.0f);
    RoadQueryResult rqNear = world.queryAtDistance(playerTripDist + 10.0f);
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
    float speedLimit = 30.0f; // ~108 km/h relaxed road-trip pace
    if (traffic && trafficCount > 0) {
        for (int i = 0; i < trafficCount; ++i) {
            const TrafficCar& tc = traffic[i];
            if (!tc.active) continue;
            float dAhead = tc.distAlongRoad - playerTripDist;
            if (dAhead < 2.0f || dAhead > 60.0f) continue;

            if (tc.direction > 0) {
                if (std::fabs(tc.laneOff - desiredLane) < 2.4f) {
                    if (dAhead < 42.0f && tc.speed < speedLimit) {
                        // Overtake around the left side if safe
                        desiredLane = -clampf(rqNear.halfWidth * 0.38f, 1.5f, 2.6f);
                    }
                    if (dAhead < 18.0f) {
                        speedLimit = std::min(speedLimit, std::max(0.0f, tc.speed - 2.0f));
                    }
                }
            } else if (desiredLane < 0.0f && dAhead < 80.0f) {
                // Oncoming traffic in left lane: tuck smoothly back right
                desiredLane = clampf(rqNear.halfWidth * 0.44f, 1.8f, 3.0f);
                if (dAhead < 34.0f) speedLimit = std::min(speedLimit, 16.0f);
            }
        }
    }

    smoothLaneTarget_ = lerpf(smoothLaneTarget_, desiredLane, clampf(dt * 2.8f, 0.0f, 1.0f));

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
    float maxCurv = std::max(std::fabs(rqNear.curvature), std::fabs(rqFar.curvature));
    if (rqCur.valid) maxCurv = std::max(maxCurv, std::fabs(rqCur.curvature));

    float targetSpd = speedLimit;
    if (maxCurv > 0.025f) targetSpd = std::min(targetSpd, 13.5f);
    else if (maxCurv > 0.015f) targetSpd = std::min(targetSpd, 19.0f);
    else if (maxCurv > 0.008f) targetSpd = std::min(targetSpd, 25.0f);

    if (rqNear.isTunnel || rqNear.isBridge) targetSpd = std::min(targetSpd, 24.0f);
    if (rqNear.surface == SURF_SNOW) targetSpd = std::min(targetSpd, 19.0f);
    else if (rqNear.surface == SURF_WET_ASPHALT || rqNear.surface == SURF_GRAVEL) {
        targetSpd = std::min(targetSpd, 23.0f);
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
