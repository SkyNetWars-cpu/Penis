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

// Strict Sony PSP hardware budgets (32 MB RAM / 2 MB eDRAM / 333 MHz MIPS)
constexpr int MAX_NODES = 64;
constexpr int MAX_EDGES = 192;
constexpr int MAX_CROSSWALKS = 128;
constexpr int MAX_BUILDINGS = 112;
constexpr int MAX_PARKS = 8;
constexpr int MAX_PARKING_LOTS = 12;
constexpr int MAX_SIDEWALKS = 48;
constexpr int MAX_PROPS = 260;
constexpr int MAX_POIS = 48;
constexpr int MAX_VEHICLES = 38;
constexpr int MAX_PEDS = 88;
constexpr int MAX_EVENTS = 6;
constexpr int MAX_PARTICLES = 128;
constexpr int MAX_SKIDS = 96;
constexpr int MAX_RAIN = 140;
constexpr int MAX_ROUTE = 40;
constexpr int MAX_NOTIFS = 4;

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

enum TimePhase : uint8_t {
    PHASE_MORNING = 0,
    PHASE_DAY,
    PHASE_EVENING,
    PHASE_NIGHT
};

enum WeatherType : uint8_t {
    W_SUNNY = 0,
    W_CLOUDY,
    W_RAIN,
    W_HEAVY_RAIN,
    W_FOG,
    W_STORM
};

enum VehicleKind : uint8_t {
    VK_PLAYER_TAXI = 0,
    VK_SEDAN,
    VK_TAXI,
    VK_BUS,
    VK_TRUCK,
    VK_VAN,
    VK_MOTORCYCLE,
    VK_POLICE,
    VK_AMBULANCE,
    VK_FIRE
};

enum DriverPersonality : uint8_t {
    DP_CAUTIOUS = 0,
    DP_AGGRESSIVE,
    DP_SLOW,
    DP_NERVOUS,
    DP_WEAVER,
    DP_LAWFUL
};

enum IncidentState : uint8_t {
    INC_NORMAL = 0,
    INC_BROKEN,
    INC_CRASHED,
    INC_PULLED_OVER
};

enum PedState : uint8_t {
    PS_WALKING = 0,
    PS_WAITING_CROSS,
    PS_CROSSING,
    PS_RUNNING_CROSS,
    PS_STANDING_CAFE,
    PS_WAITING_BUS,
    PS_HAILING_TAXI,
    PS_BOARDING_TAXI,
    PS_ALIGHTING_TAXI,
    PS_DROPPED_ITEM
};

enum PassengerType : uint8_t {
    PT_REGULAR = 0,
    PT_LATE,
    PT_WEALTHY,
    PT_TOURIST,
    PT_NIGHT,
    PT_LUGGAGE,
    PT_FAMILY,
    PT_FRIENDS,
    PT_NERVOUS,
    PT_HURRIED
};

enum TaxiMissionState : uint8_t {
    TM_IDLE = 0,
    TM_TO_PICKUP,
    TM_WAITING_PASSENGER,
    TM_BOARDING,
    TM_TO_DROPOFF,
    TM_ALIGHTING,
    TM_TO_GAS,
    TM_REFUELING,
    TM_TO_SERVICE,
    TM_SERVICING
};

enum EventKind : uint8_t {
    EV_ACCIDENT = 0,
    EV_BREAKDOWN,
    EV_ROADWORKS,
    EV_AMBULANCE,
    EV_FIRE,
    EV_POLICE_STOP,
    EV_BUS_CROWD,
    EV_JAYWALKER
};

enum CameraMode : uint8_t {
    CAM_FOLLOW = 0,
    CAM_OVERVIEW,
    CAM_DISTRICT,
    CAM_EVENT,
    CAM_CINEMATIC
};

enum POIKind : uint8_t {
    POI_REGULAR = 0,
    POI_STATION,
    POI_HOSPITAL,
    POI_MALL,
    POI_PARK,
    POI_PLAZA,
    POI_CAFE,
    POI_SHOP,
    POI_CLUB,
    POI_GAS,
    POI_SERVICE,
    POI_BUS_STOP,
    POI_WAREHOUSE,
    POI_OFFICE,
    POI_APARTMENT
};

enum BuildingStyle : uint8_t {
    BS_TOWER = 0,
    BS_APARTMENT,
    BS_OLDTOWN,
    BS_WAREHOUSE,
    BS_MALL,
    BS_HOSPITAL,
    BS_STATION,
    BS_CLUB,
    BS_GAS_CANOPY,
    BS_SERVICE_BAY,
    BS_SILO
};

enum PropKind : uint8_t {
    PR_TREE = 0,
    PR_LAMP,
    PR_BENCH,
    PR_FOUNTAIN,
    PR_STATUE,
    PR_CRANE,
    PR_BUS_SHELTER,
    PR_PUMP,
    PR_PARKED_CAR,
    PR_UMBRELLA_TABLE
};

enum UpgradeKey : uint8_t {
    UPG_ENGINE = 0,
    UPG_BRAKES,
    UPG_SUSPENSION,
    UPG_TIRES,
    UPG_CAPACITY,
    UPG_COMFORT,
    UPG_NAVIGATION,
    UPG_RELIABILITY,
    UPG_COUNT
};

struct Vec2 {
    float x, y;
};

struct Rect {
    float x, y, w, h;
};

struct DistrictBounds {
    DistrictId id;
    const char* name;
    Rect bounds;
};

struct RoadNode {
    int id;
    float x, y;
    bool hasTrafficLight;
    bool isRoundabout;
    uint8_t lightPhase; // 0=NS green, 1=NS yellow, 2=EW green, 3=EW yellow
    float lightTimer;
    int outEdges[6];
    int outCount;
    int inEdges[6];
    int inCount;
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
    uint8_t blockedReason; // 0=none, 1=accident, 2=roadworks, 3=breakdown, 4=police
    float congestion;
};

struct Crosswalk {
    float x1, y1, x2, y2;
    float cx, cy;
    float nx, ny;
    float width;
    int nodeId;
    bool isEW;
};

struct Bridge {
    float y, x0, x1, width;
};

struct ParkArea {
    float x, y, w, h;
    bool isPlaza;
};

struct Sidewalk {
    float x, y, w, h;
    bool isCobble;
};

struct Building {
    float x, y, w, h, height;
    uint32_t roofColor;
    uint32_t facadeColor;
    uint32_t trimColor;
    uint32_t signColor;
    BuildingStyle style;
    DistrictId district;
    uint8_t windowCols;
    uint16_t windowSeed;
    bool hasHelipad;
    bool hasACUnits;
    bool hasSkylight;
    char signText[12];
};

struct PropObject {
    PropKind kind;
    float x, y, radius, angle;
    uint32_t color;
    uint32_t color2;
};

struct PointOfInterest {
    int id;
    float x, y;
    float curbX, curbY;
    float heading;
    int nodeId;
    POIKind kind;
    DistrictId district;
    uint32_t accent;
    char name[24];
};

struct VehiclePhysicsState {
    float x, y;
    float vx, vy;
    float speed;
    float accel;
    float heading;
    float angularVel;
    float steerAngle;
    int8_t gear; // -1, 1..5
    float rpm;   // 0..1
    float throttle;
    float brake;
    float pitch;
    float roll;
    float vib;
    float damage;   // 0..100
    float tireWear; // 0..100
    float fuel;     // 0..100
};

struct Vehicle {
    bool active;
    bool isPlayerTaxi;
    uint16_t id;
    VehicleKind kind;
    DriverPersonality personality;
    IncidentState incident;
    float length, width, mass;
    float maxSpeed, accelPower, brakePower;
    uint32_t color, color2;
    VehiclePhysicsState phys;

    int currentEdge;
    int route[MAX_ROUTE];
    int routeLen;
    int routeIdx;
    float laneOffset;
    float targetLaneOffset;
    float desiredSpeedFactor;

    uint8_t blinker; // 0=none, 1=left, 2=right, 3=hazard
    float blinkerTimer;
    bool braking;
    bool reversing;
    bool headlightsOn;
    float doorOpenRight; // 0..1
    bool sirenActive;
    float sirenPhase;

    float stuckTimer;
    float rerouteCooldown;
    float honkCooldown;
    float busStopTimer;
    float smokeTimer;
    uint8_t lodZone; // 0..3
    uint8_t passengerCount;
};

struct Pedestrian {
    bool active;
    uint16_t id;
    float x, y, vx, vy;
    float targetX, targetY;
    float heading;
    float speed;
    float waitTimer;
    float walkCycle;
    PedState state;
    int crosswalkIdx;
    uint32_t shirtColor;
    uint32_t hairColor;
    bool hasBag;
    bool hasUmbrella;
    uint32_t umbrellaColor;
    uint8_t lodZone;
    bool isPassenger;
};

struct PassengerOrder {
    bool active;
    int pickupPoi;
    int dropoffPoi;
    PassengerType type;
    const char* name;
    const char* typeLabel;
    int baseFare;
    int estimatedFare;
    int tipBonus;
    float patience;
    float maxPatience;
    float satisfaction;
    int8_t speedPref; // -1=safe, 0=normal, 1=fast
    uint8_t count;
    bool hasLuggage;
    int pedIndex;
    uint32_t shirtColor;
    uint32_t hairColor;
    float complaintTimer;
    const char* complaintText;
};

struct CityEvent {
    bool active;
    EventKind kind;
    float x, y;
    int edgeId;
    int vehicleIdx;
    float duration;
    float remaining;
    uint8_t severity; // 0=info, 1=warn, 2=alert
    char title[32];
    char desc[48];
};

struct Particle {
    bool active;
    uint8_t kind; // 0=smoke, 1=spark, 2=splash
    float x, y, vx, vy;
    float life, maxLife, size;
    uint32_t color;
};

struct SkidMark {
    float x1, y1, x2, y2;
    float alpha;
};

struct RainDrop {
    float x, y, len, speed;
};

struct LightingPalette {
    uint8_t r, g, b;
    float alpha;
    float shadowX, shadowY, shadowAlpha;
    float lampIntensity;
    bool lampsOn;
    bool headlightsOn;
    float windowsLitRatio;
};

struct Notification {
    bool active;
    char text[48];
    uint8_t tone; // 0=info, 1=warn, 2=ok, 3=alert
    float ttl;
};

struct EconomyData {
    int32_t balance;
    int32_t totalEarned;
    int32_t completedTrips;
    int32_t cancelledTrips;
    float rating;
    uint8_t upgrades[UPG_COUNT];
};

struct AudioEventFlags {
    bool doorLatch;
    bool fareChime;
    bool thunder;
    float hornDist;
    float crashDist;
};

} // namespace ac
