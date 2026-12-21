#include "city.h"
#include <cmath>
#include <cstring>

namespace ac {

static uint32_t rngState = 2006;
static float nextRand() {
    rngState = rngState * 1664525u + 1013904223u;
    return (rngState & 0xFFFFFFu) / static_cast<float>(0x1000000u);
}

static inline uint32_t rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return (static_cast<uint32_t>(a) << 24) |
           (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(g) << 8) |
           static_cast<uint32_t>(r);
}

DistrictId CityWorld::getDistrictAt(float x, float y) const {
    if (x >= RIVER_X1 && y >= 1680.0f) return DIST_NIGHTLIFE;
    if (x < 900.0f && y < 1250.0f) return DIST_INDUSTRIAL;
    if (x < 900.0f) return DIST_RESIDENTIAL;
    if (x < RIVER_X0 && y < 830.0f) return DIST_BUSINESS;
    if (x < RIVER_X0 && y < 1950.0f) return DIST_DOWNTOWN;
    if (x >= RIVER_X1 && y < 1680.0f) return DIST_OLDTOWN;
    return DIST_NIGHTLIFE;
}

const char* CityWorld::getDistrictName(DistrictId d) const {
    switch (d) {
        case DIST_INDUSTRIAL: return "INDUSTRIAL";
        case DIST_RESIDENTIAL: return "RESIDENTIAL";
        case DIST_BUSINESS: return "BUSINESS";
        case DIST_DOWNTOWN: return "DOWNTOWN";
        case DIST_OLDTOWN: return "OLD TOWN";
        case DIST_NIGHTLIFE: return "NIGHTLIFE";
        default: return "CITY";
    }
}

int CityWorld::addNode(float x, float y, bool hasLight, bool isRb, float phaseOff, DistrictId dist) {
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
    n.district = dist;
    return id;
}

int CityWorld::addDirectedEdge(int from, int to, float roadW, float laneOffset, bool oneWay,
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
    e.cx1 = n1.x;
    e.cy1 = n1.y;
    e.cx2 = n2.x;
    e.cy2 = n2.y;
    e.ax = n1.x + rx * laneOffset;
    e.ay = n1.y + ry * laneOffset;
    e.bx = n2.x + rx * laneOffset;
    e.by = n2.y + ry * laneOffset;
    e.dirX = dirX;
    e.dirY = dirY;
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
    e.congestion = 0.0f;

    if (n1.outCount < 6) {
        n1.outEdges[n1.outCount++] = id;
    }
    return id;
}

void CityWorld::addRoadPair(int a, int b, float roadW, bool oneWay, SurfaceType surf,
                            float speedLim, DistrictId dist, bool isBridge) {
    float off = oneWay ? 0.0f : roadW * 0.23f;
    addDirectedEdge(a, b, roadW, off, oneWay, surf, speedLim, dist, isBridge, false);
    if (!oneWay) {
        addDirectedEdge(b, a, roadW, off, false, surf, speedLim, dist, isBridge, false);
    }
}

void CityWorld::generate(uint32_t seed) {
    rngState = seed;
    nodeCount = 0;
    edgeCount = 0;
    buildingCount = 0;
    poiCount = 0;
    lampCount = 0;
    treeCount = 0;

    static const float COL_X[8] = {240, 680, 1120, 1580, 2020, 2500, 2940, 3360};
    static const float ROW_Y[6] = {220, 620, 1040, 1460, 1900, 2340};

    bridges[0] = {ROW_Y[1], RIVER_X0 - 24, RIVER_X1 + 24, 78};
    bridges[1] = {ROW_Y[3], RIVER_X0 - 24, RIVER_X1 + 24, 88};
    bridges[2] = {ROW_Y[4], RIVER_X0 - 24, RIVER_X1 + 24, 76};

    int grid[8][6];
    for (int c = 0; c < 8; ++c) {
        for (int r = 0; r < 6; ++r) {
            if (c == 2 && r == 3) {
                grid[c][r] = -1;
                continue;
            }
            bool isBorder = (c == 0 || c == 7 || r == 0 || r == 5);
            bool hasLight = !isBorder && !(c == 6 && r == 2);
            grid[c][r] = addNode(COL_X[c], ROW_Y[r], hasLight, false,
                                 static_cast<float>((c * 3 + r * 5) % 4) * 5.0f,
                                 getDistrictAt(COL_X[c], ROW_Y[r]));
        }
    }

    // 8-node counter-clockwise roundabout ring at (1120, 1460)
    int rb[8];
    const float PI = 3.14159265f;
    for (int i = 0; i < 8; ++i) {
        float a = -static_cast<float>(i) * (PI / 4.0f);
        rb[i] = addNode(RB_CX + std::cos(a) * RB_R, RB_CY + std::sin(a) * RB_R,
                        false, true, 0.0f, DIST_DOWNTOWN);
    }
    for (int i = 0; i < 8; ++i) {
        addDirectedEdge(rb[i], rb[(i + 1) % 8], RB_W, 0.0f, true, SURF_ASPHALT,
                        120.0f, DIST_DOWNTOWN, false, true);
    }
    // rb[0]=E, rb[2]=N, rb[4]=W, rb[6]=S

    // Horizontal segments
    for (int r = 0; r < 6; ++r) {
        for (int c = 0; c < 7; ++c) {
            if (c == 4 && r != 1 && r != 3 && r != 4) continue;
            bool isBr = (c == 4);
            if (r == 3 && c == 1) {
                addRoadPair(grid[1][3], rb[4], 80.0f, false, SURF_ASPHALT, 165.0f, DIST_DOWNTOWN, false);
                continue;
            }
            if (r == 3 && c == 2) {
                addRoadPair(rb[0], grid[3][3], 84.0f, false, SURF_ASPHALT, 175.0f, DIST_DOWNTOWN, false);
                continue;
            }
            bool oneWay = (c >= 5 && r == 2);
            SurfaceType surf = isBr ? SURF_BRIDGE : (c >= 5 && r <= 3 ? SURF_COBBLE : SURF_ASPHALT);
            float rw = isBr ? 82.0f : (oneWay ? 48.0f : 72.0f);
            float spd = oneWay ? 115.0f : 165.0f;
            addRoadPair(grid[c][r], grid[c + 1][r], rw, oneWay, surf, spd,
                        getDistrictAt((COL_X[c] + COL_X[c + 1]) * 0.5f, ROW_Y[r]), isBr);
        }
    }

    // Vertical segments
    for (int c = 0; c < 8; ++c) {
        for (int r = 0; r < 5; ++r) {
            if (c == 2 && r == 2) {
                addRoadPair(grid[2][2], rb[2], 82.0f, false, SURF_ASPHALT, 175.0f, DIST_DOWNTOWN, false);
                continue;
            }
            if (c == 2 && r == 3) {
                addRoadPair(rb[6], grid[2][4], 82.0f, false, SURF_ASPHALT, 175.0f, DIST_DOWNTOWN, false);
                continue;
            }
            bool oneWay = (c == 6 && r < 2);
            SurfaceType surf = (c >= 5 && r <= 2) ? SURF_COBBLE : SURF_ASPHALT;
            float rw = oneWay ? 48.0f : ((c == 2 || c == 3) ? 80.0f : 68.0f);
            float spd = oneWay ? 115.0f : 165.0f;
            addRoadPair(grid[c][r], grid[c][r + 1], rw, oneWay, surf, spd,
                        getDistrictAt(COL_X[c], (ROW_Y[r] + ROW_Y[r + 1]) * 0.5f), false);
        }
    }

    // Generate buildings, streetlamps, trees and POIs inside city blocks
    for (int c = 0; c < 7; ++c) {
        if (c == 4) continue; // river column
        for (int r = 0; r < 5; ++r) {
            float bx = COL_X[c] + 44.0f;
            float by = ROW_Y[r] + 44.0f;
            float bw = COL_X[c + 1] - 44.0f - bx;
            float bh = ROW_Y[r + 1] - 44.0f - by;
            float cx = bx + bw * 0.5f;
            float cy = by + bh * 0.5f;
            DistrictId dist = getDistrictAt(cx, cy);

            // Corner lamps (capped to MAX_LAMPS)
            if (lampCount + 2 < MAX_LAMPS) {
                lamps[lampCount++] = {bx + 8, by + 8, 4};
                lamps[lampCount++] = {bx + bw - 8, by + bh - 8, 4};
            }

            // Leave parks clear at (1,1) and (6,1)
            if ((c == 1 && r == 1) || (c == 6 && r == 1)) {
                for (int t = 0; t < 6 && treeCount < MAX_TREES; ++t) {
                    trees[treeCount++] = {bx + 45 + nextRand() * (bw - 90),
                                          by + 45 + nextRand() * (bh - 90),
                                          16.0f + nextRand() * 8.0f};
                }
                if (poiCount < MAX_POIS) {
                    POI& p = pois[poiCount++];
                    p = {cx, by + bh - 12, cx, by + bh + 18, grid[c + 1][r + 1], 0, dist, "CITY PARK"};
                }
                continue;
            }

            // Skip roundabout overlapping pockets
            bool nearRb = (c == 1 || c == 2) && (r == 2 || r == 3);
            int sub = nearRb ? 1 : 2;
            float gap = 18.0f;
            float cw = (bw - 36.0f - gap * (sub - 1)) / sub;
            float ch = (bh - 36.0f - gap * (sub - 1)) / sub;
            for (int sx = 0; sx < sub; ++sx) {
                for (int sy = 0; sy < sub; ++sy) {
                    if (buildingCount >= MAX_BUILDINGS) break;
                    float x = bx + 18.0f + sx * (cw + gap);
                    float y = by + 18.0f + sy * (ch + gap);
                    if (nearRb) {
                        float dx = (x + cw * 0.5f) - RB_CX;
                        float dy = (y + ch * 0.5f) - RB_CY;
                        if (std::sqrt(dx * dx + dy * dy) < RB_R + 120.0f) continue;
                    }
                    Building& b = buildings[buildingCount++];
                    b.x = x;
                    b.y = y;
                    b.w = cw;
                    b.h = ch;
                    b.district = dist;
                    b.hasHelipad = (c == 2 && r == 0 && sx == 0 && sy == 0);
                    b.height = (dist == DIST_BUSINESS) ? 62.0f + nextRand() * 34.0f
                               : (dist == DIST_DOWNTOWN) ? 40.0f + nextRand() * 28.0f
                               : 26.0f + nextRand() * 20.0f;
                    if (dist == DIST_OLDTOWN) {
                        b.roofColor = rgba(150, 86, 64);
                        b.facadeColor = rgba(204, 180, 148);
                        b.trimColor = rgba(92, 54, 40);
                        b.signColor = rgba(251, 191, 36);
                    } else if (dist == DIST_BUSINESS) {
                        b.roofColor = rgba(66, 82, 98);
                        b.facadeColor = rgba(84, 112, 138);
                        b.trimColor = rgba(38, 48, 60);
                        b.signColor = rgba(56, 189, 248);
                    } else if (dist == DIST_NIGHTLIFE) {
                        b.roofColor = rgba(64, 58, 76);
                        b.facadeColor = rgba(92, 78, 102);
                        b.trimColor = rgba(38, 34, 48);
                        b.signColor = rgba(244, 63, 94);
                    } else if (dist == DIST_INDUSTRIAL) {
                        b.roofColor = rgba(86, 92, 98);
                        b.facadeColor = rgba(114, 118, 124);
                        b.trimColor = rgba(217, 119, 6);
                        b.signColor = rgba(245, 158, 11);
                    } else {
                        b.roofColor = rgba(94, 96, 102);
                        b.facadeColor = rgba(150, 144, 134);
                        b.trimColor = rgba(62, 64, 70);
                        b.signColor = rgba(245, 179, 26);
                    }
                    b.signText[0] = '\0';
                }
            }

            if (poiCount < MAX_POIS) {
                POI& p = pois[poiCount++];
                p.x = cx;
                p.y = by + bh - 12.0f;
                p.curbX = cx;
                p.curbY = by + bh + 18.0f;
                p.nodeId = grid[c + 1][r + 1];
                p.district = dist;
                p.kind = (c == 0 && r == 1) ? 1 : (c == 5 && r == 4) ? 2 : (c == 2 && r == 0) ? 3 : 0;
                std::strncpy(p.name, getDistrictName(dist), sizeof(p.name) - 1);
                p.name[sizeof(p.name) - 1] = '\0';
            }
        }
    }
}

void CityWorld::updateLights(float dt) {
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
    for (int i = 0; i < edgeCount; ++i) {
        if (edges[i].congestion > 0.0f) {
            edges[i].congestion -= dt * 12.0f;
            if (edges[i].congestion < 0.0f) edges[i].congestion = 0.0f;
        }
    }
}

int CityWorld::getLightStateForEdge(int edgeId) const {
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

int CityWorld::findClosestEdge(float x, float y) const {
    int best = 0;
    float bestD = 1e30f;
    for (int i = 0; i < edgeCount; ++i) {
        const RoadEdge& e = edges[i];
        float vx = e.bx - e.ax;
        float vy = e.by - e.ay;
        float lsq = vx * vx + vy * vy;
        if (lsq < 1.0f) continue;
        float t = ((x - e.ax) * vx + (y - e.ay) * vy) / lsq;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        float px = e.ax + vx * t;
        float py = e.ay + vy * t;
        float d = (x - px) * (x - px) + (y - py) * (y - py);
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    return best;
}

int CityWorld::findRouteAStar(int startNode, int goalNode, float simTime,
                              int* outEdges, int maxOut) const {
    if (startNode < 0 || goalNode < 0 || startNode == goalNode || maxOut <= 0) return 0;

    float gScore[MAX_NODES];
    float fScore[MAX_NODES];
    int cameEdge[MAX_NODES];
    int cameNode[MAX_NODES];
    bool open[MAX_NODES];
    bool closed[MAX_NODES];

    for (int i = 0; i < nodeCount; ++i) {
        gScore[i] = 1e20f;
        fScore[i] = 1e20f;
        cameEdge[i] = -1;
        cameNode[i] = -1;
        open[i] = false;
        closed[i] = false;
    }

    const RoadNode& goal = nodes[goalNode];
    auto h = [&](int id) {
        float dx = goal.x - nodes[id].x;
        float dy = goal.y - nodes[id].y;
        return std::sqrt(dx * dx + dy * dy) / 170.0f;
    };

    gScore[startNode] = 0.0f;
    fScore[startNode] = h(startNode);
    open[startNode] = true;

    int iter = 0;
    while (iter++ < 180) {
        int cur = -1;
        float bestF = 1e20f;
        for (int i = 0; i < nodeCount; ++i) {
            if (open[i] && fScore[i] < bestF) {
                bestF = fScore[i];
                cur = i;
            }
        }
        if (cur < 0) break;
        if (cur == goalNode) {
            int temp[MAX_NODES];
            int count = 0;
            int n = goalNode;
            while (n != startNode && count < MAX_NODES) {
                temp[count++] = cameEdge[n];
                n = cameNode[n];
            }
            int outN = (count < maxOut) ? count : maxOut;
            for (int i = 0; i < outN; ++i) {
                outEdges[i] = temp[count - 1 - i];
            }
            return outN;
        }
        open[cur] = false;
        closed[cur] = true;

        const RoadNode& cn = nodes[cur];
        for (int k = 0; k < cn.outCount; ++k) {
            int eid = cn.outEdges[k];
            const RoadEdge& e = edges[eid];
            if (closed[e.to]) continue;
            float cost = e.length / e.speedLimit + e.congestion * 0.08f;
            if (e.blockedUntil > simTime) cost += 45.0f;
            float tentG = gScore[cur] + cost;
            if (tentG < gScore[e.to]) {
                cameEdge[e.to] = eid;
                cameNode[e.to] = cur;
                gScore[e.to] = tentG;
                fScore[e.to] = tentG + h(e.to);
                open[e.to] = true;
            }
        }
    }
    return 0;
}

} // namespace ac
