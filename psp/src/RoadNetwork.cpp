#include "RoadNetwork.h"
#include <cmath>

namespace ac {

void RoadNetwork::reset() {
    nodeCount = 0;
    edgeCount = 0;
    crosswalkCount = 0;
}

int RoadNetwork::addNode(float x, float y, bool hasLight, bool isRb, float phaseOff, DistrictId dist) {
    if (nodeCount >= MAX_NODES) return -1;
    int id = nodeCount++;
    RoadNode& n = nodes[id];
    n.id = id;
    n.x = x;
    n.y = y;
    n.hasTrafficLight = hasLight;
    n.isRoundabout = isRb;
    n.lightPhase = 0;
    n.lightTimer = phaseOff;
    n.outCount = 0;
    n.inCount = 0;
    n.district = dist;
    return id;
}

int RoadNetwork::addDirectedEdge(int from, int to, float roadW, float laneOffset, bool oneWay,
                                 SurfaceType surf, float speedLim, DistrictId dist,
                                 bool isBridge, bool isRb) {
    if (edgeCount >= MAX_EDGES || from < 0 || to < 0) return -1;
    RoadNode& n1 = nodes[from];
    RoadNode& n2 = nodes[to];
    float dx = n2.x - n1.x;
    float dy = n2.y - n1.y;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1.0f) return -1;
    float dirX = dx / len;
    float dirY = dy / len;
    float rx = -dirY;
    float ry = dirX;

    int id = edgeCount++;
    RoadEdge& e = edges[id];
    e.id = id;
    e.from = from;
    e.to = to;
    e.cx1 = n1.x; e.cy1 = n1.y;
    e.cx2 = n2.x; e.cy2 = n2.y;
    e.ax = n1.x + rx * laneOffset;
    e.ay = n1.y + ry * laneOffset;
    e.bx = n2.x + rx * laneOffset;
    e.by = n2.y + ry * laneOffset;
    e.dirX = dirX; e.dirY = dirY;
    e.heading = std::atan2(dirY, dirX);
    e.length = len;
    e.roadWidth = roadW;
    e.speedLimit = speedLim;
    e.oneWay = oneWay;
    e.isBridge = isBridge;
    e.isRoundabout = isRb;
    e.surface = surf;
    e.district = dist;
    e.blockedUntil = 0.0f;
    e.blockedReason = 0;
    e.congestion = 0.0f;

    if (n1.outCount < 6) n1.outEdges[n1.outCount++] = id;
    if (n2.inCount < 6) n2.inEdges[n2.inCount++] = id;
    return id;
}

void RoadNetwork::addRoadSegment(int a, int b, float roadW, bool oneWay, SurfaceType surf,
                                 float speedLim, DistrictId dist, bool isBridge) {
    float off = oneWay ? 0.0f : roadW * 0.23f;
    addDirectedEdge(a, b, roadW, off, oneWay, surf, speedLim, dist, isBridge, false);
    if (!oneWay) {
        addDirectedEdge(b, a, roadW, off, false, surf, speedLim, dist, isBridge, false);
    }
}

void RoadNetwork::buildCrosswalks() {
    crosswalkCount = 0;
    for (int i = 0; i < nodeCount; ++i) {
        const RoadNode& n = nodes[i];
        if (!n.hasTrafficLight || n.isRoundabout) continue;
        for (int k = 0; k < n.outCount; ++k) {
            if (crosswalkCount >= MAX_CROSSWALKS) return;
            const RoadEdge& e = edges[n.outEdges[k]];
            if (e.isBridge || e.isRoundabout || e.length < 150.0f) continue;

            float dist = e.roadWidth * 0.56f + 16.0f;
            float cx = n.x + e.dirX * dist;
            float cy = n.y + e.dirY * dist;
            float nx = -e.dirY;
            float ny = e.dirX;
            float half = e.roadWidth * 0.46f;

            Crosswalk& cw = crosswalks[crosswalkCount++];
            cw.cx = cx; cw.cy = cy;
            cw.nx = nx; cw.ny = ny;
            cw.x1 = cx - nx * half; cw.y1 = cy - ny * half;
            cw.x2 = cx + nx * half; cw.y2 = cy + ny * half;
            cw.width = e.roadWidth * 0.92f;
            cw.nodeId = n.id;
            cw.isEW = (std::fabs(e.dirX) > std::fabs(e.dirY));
        }
    }
}

void RoadNetwork::updateLights(float dt) {
    static const float DUR[4] = {9.5f, 2.2f, 9.5f, 2.2f};
    for (int i = 0; i < nodeCount; ++i) {
        RoadNode& n = nodes[i];
        if (!n.hasTrafficLight) continue;
        n.lightTimer += dt;
        while (n.lightTimer >= DUR[n.lightPhase]) {
            n.lightTimer -= DUR[n.lightPhase];
            n.lightPhase = static_cast<uint8_t>((n.lightPhase + 1) & 3);
        }
    }
}

void RoadNetwork::decayCongestion(float dt) {
    for (int i = 0; i < edgeCount; ++i) {
        edges[i].congestion = clampf(edges[i].congestion - dt * 14.0f, 0.0f, 80.0f);
    }
}

int RoadNetwork::getLightStateForEdge(int edgeId) const {
    if (edgeId < 0 || edgeId >= edgeCount) return 0;
    const RoadEdge& e = edges[edgeId];
    const RoadNode& target = nodes[e.to];
    if (!target.hasTrafficLight) return 0;
    bool isEW = std::fabs(e.dirX) > std::fabs(e.dirY);
    if (isEW) {
        if (target.lightPhase == 2) return 0;
        if (target.lightPhase == 3) return 1;
        return 2;
    } else {
        if (target.lightPhase == 0) return 0;
        if (target.lightPhase == 1) return 1;
        return 2;
    }
}

bool RoadNetwork::isCrosswalkGreenForPed(int cwIdx) const {
    if (cwIdx < 0 || cwIdx >= crosswalkCount) return true;
    const Crosswalk& cw = crosswalks[cwIdx];
    const RoadNode& n = nodes[cw.nodeId];
    if (!n.hasTrafficLight) return true;
    return cw.isEW ? (n.lightPhase == 0) : (n.lightPhase == 2);
}

void RoadNetwork::blockEdge(int edgeId, float duration, float simTime, uint8_t reason) {
    if (edgeId < 0 || edgeId >= edgeCount) return;
    edges[edgeId].blockedUntil = simTime + duration;
    edges[edgeId].blockedReason = reason;
}

bool RoadNetwork::isEdgeBlocked(int edgeId, float simTime) const {
    if (edgeId < 0 || edgeId >= edgeCount) return false;
    return edges[edgeId].blockedUntil > simTime;
}

int RoadNetwork::findClosestEdge(float x, float y) const {
    int best = 0;
    float bestD = 1e30f;
    for (int i = 0; i < edgeCount; ++i) {
        const RoadEdge& e = edges[i];
        float vx = e.bx - e.ax;
        float vy = e.by - e.ay;
        float lsq = vx * vx + vy * vy;
        if (lsq < 1.0f) continue;
        float t = clampf(((x - e.ax) * vx + (y - e.ay) * vy) / lsq, 0.0f, 1.0f);
        float px = e.ax + vx * t;
        float py = e.ay + vy * t;
        float d = dist2f(x, y, px, py);
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

int RoadNetwork::getRandomNode(FastRng& rng, int exclude, bool avoidOldTown) const {
    for (int attempt = 0; attempt < 24; ++attempt) {
        int id = rng.rangeInt(0, nodeCount - 1);
        if (id == exclude) continue;
        if (avoidOldTown && nodes[id].district == DIST_OLDTOWN) continue;
        return id;
    }
    return (exclude == 0 && nodeCount > 1) ? 1 : 0;
}

} // namespace ac
