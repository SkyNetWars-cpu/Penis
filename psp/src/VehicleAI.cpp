#include "VehicleAI.h"
#include "MathUtil.h"
#include <cmath>

namespace ac {

AIOutput VehicleAI::compute(Vehicle& v, float dt, const RoadNetwork& net, const NavigationSystem& nav,
                            const Vehicle* allVehicles, const int* nearIdx, int nearCount,
                            const Pedestrian* peds, int pedCount,
                            float weatherSafety, float simTime,
                            float speedMult, const Vec2* pullOver, bool forceStop) const {
    AIOutput out{0.0f, 0.0f, 0.0f, false, false, false, false};

    if (forceStop || v.incident != INC_NORMAL) {
        out.brake = 0.88f;
        if (v.incident == INC_BROKEN || v.incident == INC_CRASHED) v.blinker = 3;
        return out;
    }

    if (v.busStopTimer > 0.0f) {
        v.busStopTimer -= dt;
        out.brake = 0.72f;
        v.blinker = 2;
        return out;
    }

    v.rerouteCooldown = (v.rerouteCooldown > dt) ? (v.rerouteCooldown - dt) : 0.0f;
    v.honkCooldown = (v.honkCooldown > dt) ? (v.honkCooldown - dt) : 0.0f;

    if (v.currentEdge < 0 || v.currentEdge >= net.edgeCount) {
        out.brake = 0.4f;
        out.reachedEnd = true;
        return out;
    }

    const RoadEdge& e0 = net.edges[v.currentEdge];

    // Dynamic rerouting when blocked ahead
    if (v.rerouteCooldown <= 0.0f && v.routeIdx + 1 < v.routeLen &&
        nav.hasBlockedEdgeAhead(net, v.route, v.routeLen, v.routeIdx, simTime, 4)) {
        int destNode = net.edges[v.route[v.routeLen - 1]].to;
        int found = nav.findRoute(net, e0.to, destNode, simTime, &v.route[1], MAX_ROUTE - 1, true, true);
        if (found > 0) {
            v.route[0] = v.currentEdge;
            v.routeLen = 1 + found;
            v.routeIdx = 0;
            v.rerouteCooldown = 6.0f;
            out.rerouted = true;
        }
    }

    // Advance route edge cleanly as car enters the intersection zone
    const RoadEdge* nextEdge = (v.routeIdx + 1 < v.routeLen) ? &net.edges[v.route[v.routeIdx + 1]] : nullptr;
    float proj = (v.phys.x - e0.ax) * e0.dirX + (v.phys.y - e0.ay) * e0.dirY;
    float switchDist = e0.isRoundabout ? 18.0f : (nextEdge ? e0.roadWidth * 0.30f : 16.0f);
    if (e0.length - proj < switchDist) {
        if (nextEdge) {
            v.currentEdge = nextEdge->id;
            v.routeIdx++;
            if (v.kind == VK_BUS && !nextEdge->isBridge && !nextEdge->isRoundabout &&
                (static_cast<int>(simTime * 13) + v.id) % 9 == 0) {
                v.busStopTimer = 3.2f;
            }
        } else {
            out.reachedEnd = true;
        }
    }

    const RoadEdge& cur = net.edges[v.currentEdge];
    const RoadEdge* upcoming = (v.routeIdx + 1 < v.routeLen) ? &net.edges[v.route[v.routeIdx + 1]] : nullptr;
    float curProj = clampf((v.phys.x - cur.ax) * cur.dirX + (v.phys.y - cur.ay) * cur.dirY, 0.0f, cur.length);
    float distEnd = cur.length - curProj;

    // Slight lane offset only when passing a blocked obstacle on the same edge
    float maxSafeOff = clampf(cur.roadWidth * 0.14f, 0.0f, 8.0f);
    if (net.isEdgeBlocked(cur.id, simTime)) v.targetLaneOffset = maxSafeOff;
    else v.targetLaneOffset = 0.0f;
    v.laneOffset += (v.targetLaneOffset - v.laneOffset) * clampf(dt * 4.0f, 0.0f, 1.0f);

    bool nearPullOver = (pullOver != nullptr) && !upcoming && (distEnd < 140.0f || distf(pullOver->x, pullOver->y, v.phys.x, v.phys.y) < 120.0f);

    // Compute road target using tight Bezier corner arc + Stanley cross-track error correction
    float laneNx = -cur.dirY, laneNy = cur.dirX;
    float tx = 0.0f, ty = 0.0f;
    float targetHeading = cur.heading;

    if (nearPullOver) {
        tx = pullOver->x;
        ty = pullOver->y;
        targetHeading = std::atan2(ty - v.phys.y, tx - v.phys.x);
    } else if (cur.isRoundabout) {
        // Stay precisely on the roundabout arc circle of radius RB_R
        float rx = v.phys.x - RB_CX;
        float ry = v.phys.y - RB_CY;
        float ang = std::atan2(ry, rx);
        // Counter-clockwise in screen space (+X right, +Y down => decreasing angle)
        float lookAng = ang - 0.36f;
        tx = RB_CX + std::cos(lookAng) * RB_R;
        ty = RB_CY + std::sin(lookAng) * RB_R;
        targetHeading = lookAng - PI_F * 0.5f;
        if (upcoming && distEnd < 30.0f) {
            tx = upcoming->ax + upcoming->dirX * 26.0f;
            ty = upcoming->ay + upcoming->dirY * 26.0f;
            targetHeading = std::atan2(ty - v.phys.y, tx - v.phys.x);
        }
    } else {
        float turnWindow = clampf(cur.roadWidth * 0.85f, 36.0f, 68.0f);
        if (upcoming && distEnd < turnWindow) {
            // Smooth quadratic Bezier corner arc across the intersection pavement
            const RoadNode& pivot = net.nodes[cur.to];
            float p0x = cur.bx - cur.dirX * turnWindow * 0.55f;
            float p0y = cur.by - cur.dirY * turnWindow * 0.55f;
            float p1x = pivot.x + (cur.dirX * laneNx + upcoming->dirX * (-upcoming->dirY)) * 0.0f;
            float p1y = pivot.y;
            float p2x = upcoming->ax + upcoming->dirX * turnWindow * 0.55f;
            float p2y = upcoming->ay + upcoming->dirY * turnWindow * 0.55f;
            float u = clampf(1.0f - distEnd / turnWindow, 0.0f, 0.95f);
            float inv = 1.0f - u;
            tx = inv * inv * p0x + 2.0f * inv * u * p1x + u * u * p2x;
            ty = inv * inv * p0y + 2.0f * inv * u * p1y + u * u * p2y;
            targetHeading = std::atan2(ty - v.phys.y, tx - v.phys.x);
        } else {
            // Stanley lane-tracking controller keeps cars strictly inside their lane!
            float cte = ((v.phys.x - cur.ax) * laneNx + (v.phys.y - cur.ay) * laneNy) - v.laneOffset;
            float look = clampf(v.phys.speed * 0.30f + 24.0f, 24.0f, 52.0f);
            float pT = clampf(curProj + look, 0.0f, cur.length);
            tx = cur.ax + cur.dirX * pT + laneNx * v.laneOffset;
            ty = cur.ay + cur.dirY * pT + laneNy * v.laneOffset;
            float cteAngle = std::atan2(-1.65f * cte, v.phys.speed + 22.0f);
            targetHeading = wrapAngle(cur.heading + clampf(cteAngle, -0.58f, 0.58f));
        }
    }

    // Turn signals
    if (upcoming && distEnd < 120.0f && !cur.isRoundabout) {
        float diff = angleDiff(cur.heading, upcoming->heading);
        if (diff > 0.38f) v.blinker = 2;
        else if (diff < -0.38f) v.blinker = 1;
        else if (v.blinker != 3) v.blinker = 0;
    } else if (nearPullOver) {
        v.blinker = 2;
    } else if (v.blinker != 3) {
        v.blinker = 0;
    }

    float headingErr = angleDiff(v.phys.heading, targetHeading);
    out.steer = clampf(headingErr * 1.85f, -0.62f, 0.62f);

    bool ignoreRed = v.sirenActive && (v.kind == VK_AMBULANCE || v.kind == VK_FIRE || v.kind == VK_POLICE);
    RuleResult r = rules_.evaluate(v, cur, upcoming, net, distEnd,
                                   allVehicles, nearIdx, nearCount, peds, pedCount,
                                   weatherSafety, simTime, ignoreRed);
    out.blocked = r.blockedByTraffic;

    float goalSpd = r.targetSpeed * speedMult;
    // Slow proportionally on sharp heading error so cars never overshoot corners onto sidewalks
    float turnAbs = std::fabs(headingErr);
    if (turnAbs > 0.25f) {
        float cap = clampf(155.0f - turnAbs * 115.0f, 38.0f, 155.0f);
        if (cap < goalSpd) goalSpd = cap;
    }
    if (nearPullOver) {
        float dp = distf(pullOver->x, pullOver->y, v.phys.x, v.phys.y);
        float pullSpd = (dp > 8.0f) ? (dp - 8.0f) * 1.25f : 0.0f;
        if (pullSpd < goalSpd) goalSpd = pullSpd;
    }

    float err = goalSpd - v.phys.speed;
    if (err > 5.0f) { out.throttle = clampf(0.22f + err / 88.0f, 0.0f, 1.0f); out.brake = 0.0f; }
    else if (err < -7.0f) { out.throttle = 0.0f; out.brake = clampf(-err / 72.0f, 0.0f, 1.0f); }
    else { out.throttle = (goalSpd > 6.0f) ? 0.14f : 0.0f; out.brake = (goalSpd <= 4.0f) ? 0.58f : 0.0f; }

    if (v.phys.speed < 8.0f && !r.stoppedAtRed && !r.yieldedToPed && !nearPullOver) {
        v.stuckTimer += dt;
        if (v.stuckTimer > 3.2f && v.honkCooldown <= 0.0f &&
            (v.personality == DP_AGGRESSIVE || v.personality == DP_NERVOUS)) {
            out.wantsHonk = true;
            v.honkCooldown = 11.0f;
        }
        if (v.stuckTimer > 7.5f) {
            if (upcoming && distEnd < cur.roadWidth * 1.15f) {
                v.currentEdge = upcoming->id;
                v.routeIdx++;
                v.phys.heading = upcoming->heading;
                v.phys.speed = 24.0f;
            } else {
                // Re-align gently along current lane centerline
                v.phys.heading = cur.heading;
                v.phys.speed = 20.0f;
            }
            v.stuckTimer = 0.0f;
        }
    } else {
        v.stuckTimer = (v.stuckTimer > dt * 2.0f) ? (v.stuckTimer - dt * 2.0f) : 0.0f;
    }

    return out;
}

} // namespace ac
