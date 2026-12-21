#include "TrafficRules.h"
#include "MathUtil.h"
#include <cmath>

namespace ac {

RuleResult TrafficRules::evaluate(const Vehicle& v, const RoadEdge& edge, const RoadEdge* nextEdge,
                                  const RoadNetwork& net, float distEnd,
                                  const Vehicle* allVehicles, const int* nearIdx, int nearCount,
                                  const Pedestrian* peds, int pedCount,
                                  float weatherSafety, float simTime, bool ignoreRed) const {
    RuleResult r{0.0f, false, false, false};
    float baseLim = edge.speedLimit * v.desiredSpeedFactor * weatherSafety;
    if (ignoreRed) baseLim *= 1.32f;
    r.targetSpeed = (v.maxSpeed < baseLim) ? v.maxSpeed : baseLim;

    // 1. Slow down before corners
    if (nextEdge) {
        float turn = std::fabs(angleDiff(edge.heading, nextEdge->heading));
        if (turn > 0.35f && distEnd < 115.0f) {
            float turnSpd = edge.isRoundabout ? 92.0f : clampf(128.0f - turn * 48.0f, 58.0f, 120.0f);
            float blend = clampf((distEnd - 22.0f) / 95.0f, 0.0f, 1.0f);
            float sp = turnSpd + (baseLim - turnSpd) * blend;
            if (sp < r.targetSpeed) r.targetSpeed = sp;
        }
    }

    // 2. Traffic lights
    if (!ignoreRed) {
        int light = net.getLightStateForEdge(edge.id);
        float stopDist = distEnd - (edge.roadWidth * 0.62f + 12.0f);
        bool reckless = (v.personality == DP_AGGRESSIVE && light == 1 && stopDist < 45.0f);
        if ((light == 2 || (light == 1 && !reckless)) && stopDist < 110.0f && stopDist > -14.0f) {
            if (stopDist <= 22.0f) { r.targetSpeed = 0.0f; r.stoppedAtRed = true; }
            else {
                float safe = (stopDist - 14.0f) * 1.45f;
                if (safe < r.targetSpeed) r.targetSpeed = safe;
                if (safe < 12.0f) r.stoppedAtRed = true;
            }
        }
    }

    // 3. Blocked lane ahead
    if (nextEdge && net.isEdgeBlocked(nextEdge->id, simTime) && distEnd < 78.0f) {
        float safe = clampf((distEnd - 30.0f) * 1.2f, 0.0f, r.targetSpeed);
        r.targetSpeed = safe;
        r.blockedByTraffic = true;
    }
    if (net.isEdgeBlocked(edge.id, simTime) && !ignoreRed && v.incident == INC_NORMAL) {
        if (r.targetSpeed > 42.0f) r.targetSpeed = 42.0f;
        r.blockedByTraffic = true;
    }

    // 4. Safe following distance behind vehicles ahead
    float fx = std::cos(v.phys.heading), fy = std::sin(v.phys.heading);
    float desiredGap = v.length * 0.85f + 24.0f + v.phys.speed * 0.36f;

    for (int k = 0; k < nearCount; ++k) {
        const Vehicle& o = allVehicles[nearIdx[k]];
        if (!o.active || o.id == v.id) continue;
        // Do not lock onto oncoming traffic travelling in the opposite lane
        float dirDot = std::cos(v.phys.heading) * std::cos(o.phys.heading) +
                       std::sin(v.phys.heading) * std::sin(o.phys.heading);
        if (dirDot < -0.5f && !edge.oneWay) continue;
        float dx = o.phys.x - v.phys.x;
        float dy = o.phys.y - v.phys.y;
        float fwd = dx * fx + dy * fy;
        if (fwd <= 4.0f || fwd > 155.0f) continue;
        float lat = std::fabs(-dx * fy + dy * fx);
        if (lat < (v.width + o.width) * 0.50f + 5.0f) {
            float gap = fwd - (v.length + o.length) * 0.5f;
            if (gap < desiredGap) {
                r.blockedByTraffic = true;
                if (gap <= 10.0f) r.targetSpeed = 0.0f;
                else {
                    float safe = o.phys.speed * 0.88f + ((gap > 14.0f) ? (gap - 14.0f) * 1.5f : 0.0f);
                    if (safe < r.targetSpeed) r.targetSpeed = safe;
                }
            }
        }
    }

    // 5. Yield to pedestrians crossing
    if (v.lodZone <= 1) {
        for (int i = 0; i < pedCount; ++i) {
            const Pedestrian& p = peds[i];
            if (!p.active) continue;
            if (p.state != PS_CROSSING && p.state != PS_RUNNING_CROSS && p.state != PS_DROPPED_ITEM) continue;
            float dx = p.x - v.phys.x, dy = p.y - v.phys.y;
            float fwd = dx * fx + dy * fy;
            if (fwd < 6.0f || fwd > 94.0f) continue;
            float lat = std::fabs(-dx * fy + dy * fx);
            if (lat < v.width * 0.9f + 16.0f) {
                r.yieldedToPed = true;
                r.targetSpeed = (fwd < 42.0f) ? 0.0f : clampf((fwd - 28.0f) * 1.3f, 0.0f, r.targetSpeed);
            }
        }
    }

    return r;
}

} // namespace ac
