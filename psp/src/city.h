#pragma once
#include <cstdint>

namespace ac {

constexpr float WORLD_W = 3600.0f;
constexpr float WORLD_H = 2560.0f;
constexpr float RIVER_X0 = 2165.0f;
constexpr float RIVER_X1 = 2355.0f;
constexpr float RB_CX = 1120.0f;
constexpr float RB_CY = 1460.0f;
constexpr float RB_R = 112.0f;
constexpr float RB_W = 66.0f;

constexpr int MAX_NODES = 64;
constexpr int MAX_EDGES = 192;
constexpr int MAX_BUILDINGS = 96;
constexpr int MAX_POIS = 40;
constexpr int MAX_LAMPS = 96;
constexpr int MAX_TREES = 72;

enum DistrictId : uint8_t {
    DIST_INDUSTRIAL = 0,
    DIST_RESIDENTIAL,
    DIST_BUSINESS,
    DIST_DOWNTOWN,
    DIST_OLDTOWN,
    DIST_NIGHTLIFE
};

enum SurfaceType : uint8_t {
    SURF_ASPHALT = 0,
    SURF_COBBLE,
    SURF_BRIDGE
};

struct RoadNode {
    int id;
    float x, y;
    bool hasTrafficLight;
    bool isRoundabout;
    uint8_t lightPhase; // 0=NS green, 1=NS yel, 2=EW green, 3=EW yel
    float lightTimer;
    int outEdges[6];
    int outCount;
    DistrictId district;
};

struct RoadEdge {
    int id;
    int from, to;
    float ax, ay, bx, by;
    float cx1, cy1, cx2, cy2;
    float dirX, dirY;
    float heading;
    float length;
    float roadWidth;
    float speedLimit;
    bool oneWay;
    bool isBridge;
    bool isRoundabout;
    SurfaceType surface;
    DistrictId district;
    float blockedUntil;
    float congestion;
};

struct Building {
    float x, y, w, h, height;
    uint32_t roofColor;
    uint32_t facadeColor;
    uint32_t trimColor;
    DistrictId district;
    bool hasHelipad;
    uint32_t signColor;
    char signText[12];
};

struct POI {
    float x, y;
    float curbX, curbY;
    int nodeId;
    uint8_t kind; // 0=regular, 1=gas, 2=service, 3=hospital, 4=station
    DistrictId district;
    char name[24];
};

struct Prop {
    float x, y, r;
};

struct Bridge {
    float y, x0, x1, width;
};

class CityWorld {
public:
    RoadNode nodes[MAX_NODES];
    int nodeCount = 0;

    RoadEdge edges[MAX_EDGES];
    int edgeCount = 0;

    Building buildings[MAX_BUILDINGS];
    int buildingCount = 0;

    POI pois[MAX_POIS];
    int poiCount = 0;

    Prop lamps[MAX_LAMPS];
    int lampCount = 0;

    Prop trees[MAX_TREES];
    int treeCount = 0;

    Bridge bridges[3];

    void generate(uint32_t seed = 2006);
    void updateLights(float dt);
    int getLightStateForEdge(int edgeId) const; // 0=green, 1=yellow, 2=red
    int findClosestEdge(float x, float y) const;
    int findRouteAStar(int startNode, int goalNode, float simTime, int* outEdges, int maxOut) const;
    DistrictId getDistrictAt(float x, float y) const;
    const char* getDistrictName(DistrictId d) const;

private:
    int addNode(float x, float y, bool hasLight, bool isRb, float phaseOff, DistrictId dist);
    int addDirectedEdge(int from, int to, float roadW, float laneOffset, bool oneWay,
                        SurfaceType surf, float speedLim, DistrictId dist, bool isBridge, bool isRb);
    void addRoadPair(int a, int b, float roadW, bool oneWay, SurfaceType surf,
                     float speedLim, DistrictId dist, bool isBridge);
};

} // namespace ac
