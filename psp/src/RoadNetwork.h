#pragma once
#include "types.h"
#include "MathUtil.h"

namespace ac {

class RoadNetwork {
public:
    RoadNode nodes[MAX_NODES];
    int nodeCount = 0;

    RoadEdge edges[MAX_EDGES];
    int edgeCount = 0;

    Crosswalk crosswalks[MAX_CROSSWALKS];
    int crosswalkCount = 0;

    void reset();
    int addNode(float x, float y, bool hasLight, bool isRb, float phaseOff, DistrictId dist);
    int addDirectedEdge(int from, int to, float roadW, float laneOffset, bool oneWay,
                        SurfaceType surf, float speedLim, DistrictId dist,
                        bool isBridge, bool isRb);
    void addRoadSegment(int a, int b, float roadW, bool oneWay, SurfaceType surf,
                        float speedLim, DistrictId dist, bool isBridge);
    void buildCrosswalks();

    void updateLights(float dt);
    void decayCongestion(float dt);
    int getLightStateForEdge(int edgeId) const; // 0=green, 1=yellow, 2=red
    bool isCrosswalkGreenForPed(int cwIdx) const;
    void blockEdge(int edgeId, float duration, float simTime, uint8_t reason);
    bool isEdgeBlocked(int edgeId, float simTime) const;
    int findClosestEdge(float x, float y) const;
    int getRandomNode(FastRng& rng, int exclude = -1, bool avoidOldTown = false) const;
};

} // namespace ac
