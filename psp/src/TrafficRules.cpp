#include "TrafficRules.h"
#include "MathUtil.h"
#include <cmath>

namespace ac {

RuleResult TrafficRules::evaluate(const Vehicle& v, const RoadEdge& edge, const RoadEdge* nextEdge,
                                  const RoadNetwork& net, float distEnd,
                                  const Vehicle* allVehicles, const int* nearIdx, int nearCount,
                                  const Pedestrian* peds, int pedCount,
                                  float weatherSafety, float simTime, bool ignoreRed) const {
    RuleResult r{0.0f, false, false, false, false};
    float baseLim = edge.speedLimit * v.desiredSpeedFactor * weatherSafety;
    if (ignoreRed) baseLim *= 1.32f;
    r.targetSpeed = (v.maxSpeed < baseLim) ? v.maxSpeed : baseLim;

    // 1. Slow down smoothly before sharp turns
    if (nextEdge) {
        float turn = std::fabs(angleDiff(edge.heading, nextEdge->heading));
        if (turn > 0.35f && distEnd < 105.0f) {
            float turnSpd = edge.isRoundabout ? 105.0f : clampf(138.0f - turn * 48.0f, 68.0f, 130.0f);
            float blend = clampf((distEnd - 20.0f) / 85.0f, 0.0f, 1.0f);
            float sp = turnSpd + (baseLim - turnSpd) * blend;
            if (sp < r.targetSpeed) r.targetSpeed = sp;
        }
    }

    // 2. Traffic lights (only before stop line; cars already past stop line clear the intersection!)
    if (!ignoreRed) {
        int light = net.getLightStateForEdge(edge.id);
        float stopDist = distEnd - (edge.roadWidth * 0.56f + 10.0f);
        bool reckless = (v.personality == DP_AGGRESSIVE && light == 1 && stopDist < 42.0f);
        if ((light == 2 || (light == 1 && !reckless)) && stopDist < 96.0f && stopDist > 2.0f) {
            if (stopDist <= 18.0f) { r.targetSpeed = 0.0f; r.stoppedAtRed = true; }
            else {
                float safe = (stopDist - 12.0f) * 1.65f;
                if (safe < r.targetSpeed) r.targetSpeed = safe;
                if (safe < 10.0f) r.stoppedAtRed = true;
            }
        }
    }

    // 3. Blocked lane ahead -> slow slightly & signal overtake instead of dead-stopping
    if (nextEdge && net.isEdgeBlocked(nextEdge->id, simTime) && distEnd < 72.0f) {
        float safe = clampf((distEnd - 20.0f) * 1.35f, 32.0f, r.targetSpeed);
        if (safe < r.targetSpeed) r.targetSpeed = safe;
        r.blockedByTraffic = true;
        r.shouldOvertake = true;
    }
    if (net.isEdgeBlocked(edge.id, simTime) && !ignoreRed && v.incident == INC_NORMAL) {
        if (r.targetSpeed > 65.0f) r.targetSpeed = 65.0f;
        r.blockedByTraffic = true;
        r.shouldOvertake = true;
    }

    // 4. Smart car-following + mathematically deadlock-free intersection right-of-way
    float fx = std::cos(v.phys.heading), fy = std::sin(v.phys.heading);
    float desiredGap = v.length * 0.42f + 16.0f + v.phys.speed * 0.24f;
    const RoadNode& endNode = net.nodes[edge.to];
    float myDistNode = distf(v.phys.x, v.phys.y, endNode.x, endNode.y);

    for (int k = 0; k < nearCount; ++k) {
        const Vehicle& o = allVehicles[nearIdx[k]];
        if (!o.active || o.id == v.id) continue;

        float dx = o.phys.x - v.phys.x;
        float dy = o.phys.y - v.phys.y;
        float fwd = dx * fx + dy * fy;
        if (fwd <= 4.0f || fwd > 135.0f) continue;

        float dirDot = fx * std::cos(o.phys.heading) + fy * std::sin(o.phys.heading);
        // Ignore oncoming opposite-lane vehicles on two-way streets
        if (dirDot < -0.35f && !edge.oneWay) continue;

        float lat = std::fabs(-dx * fy + dy * fx);

        // Cross traffic inside an intersection: deterministic right-of-way (NEVER mutual freeze!)
        if (dirDot <= 0.45f) {
            if (lat < (v.width + o.width) * 0.55f + 10.0f && fwd < (v.length + o.length) * 0.65f + 14.0f) {
                float oDistNode = distf(o.phys.x, o.phys.y, endNode.x, endNode.y);
                bool otherHasPriority = (oDistNode + 6.0f < myDistNode) ||
                                        (std::fabs(oDistNode - myDistNode) <= 6.0f && o.id < v.id);
                if (otherHasPriority && o.phys.speed > 10.0f) {
                    if (r.targetSpeed > 22.0f) r.targetSpeed = 22.0f;
                    r.blockedByTraffic = true;
                }
            }
            continue;
        }

        // Same-lane car following
        if (lat < (v.width + o.width) * 0.48f + 4.0f) {
            // If car ahead is broken down or stopped at a bus stop, smoothly pass around it!
            if ((o.incident != INC_NORMAL || o.busStopTimer > 0.0f) && fwd < 120.0f) {
                r.shouldOvertake = true;
                if (r.targetSpeed > 72.0f) r.targetSpeed = 72.0f;
                continue;
            }
            float gap = fwd - (v.length + o.length) * 0.5f;
            if (gap < desiredGap) {
                r.blockedByTraffic = true;
                if (gap <= 7.0f) r.targetSpeed = 0.0f;
                else {
                    float safe = o.phys.speed * 0.94f + ((gap > 10.0f) ? (gap - 10.0f) * 1.85f : 0.0f);
                    if (safe < r.targetSpeed) r.targetSpeed = safe;
                }
            }
        }
    }

    // 5. Yield to pedestrians actually crossing directly in front of our bumper
    if (v.lodZone <= 1) {
        for (int i = 0; i < pedCount; ++i) {
            const Pedestrian& p = peds[i];
            if (!p.active) continue;
            if (p.state != PS_CROSSING && p.state != PS_RUNNING_CROSS && p.state != PS_DROPPED_ITEM) continue;
            float dx = p.x - v.phys.x, dy = p.y - v.phys.y;
            float fwd = dx * fx + dy * fy;
            if (fwd < 6.0f || fwd > 82.0f) continue;
            float lat = std::fabs(-dx * fy + dy * fx);
            if (lat < v.width * 0.85f + 12.0f) {
                r.yieldedToPed = true;
                r.targetSpeed = (fwd < 34.0f) ? 0.0f : clampf((fwd - 22.0f) * 1.45f, 0.0f, r.targetSpeed);
            }
        }
    }

    return r;
}

} // namespace ac
