#pragma once
#include <cstdint>

namespace ir {

// ---------- Strict Sony PSP / PSP Street (E1000) Budgets ----------
constexpr int SCR_W = 480;
constexpr int SCR_H = 272;
constexpr int BUF_W = 512;

// 16-bit GU_PSM_5650 double framebuffer + 16-bit depth = 835 KB (leaves ~1.2 MB VRAM free!)
constexpr uint32_t VRAM_SIZE_BYTES = 2u * 1024u * 1024u;
constexpr uint32_t VRAM_FB_BYTES   = BUF_W * SCR_H * 2u; // 278,528 B each
constexpr uint32_t VRAM_TEX_OFFSET = VRAM_FB_BYTES * 3u; // 835,584 B (draw + disp + depth)

// World streaming pool (zero runtime heap allocation)
constexpr int MAX_ACTIVE_SEGMENTS = 18;      // Object pool size (~3.2 km window)
constexpr int SEG_SAMPLES         = 13;      // 12 quads per segment (15..22 m/quad)
constexpr int MAX_SEG_PROPS       = 36;      // Modular objects per segment
constexpr int MAX_SEG_STRUCTS     = 8;       // Bridges, arches, cafes, gantries
constexpr int HISTORY_SIZE        = 48;      // Anti-repeat rolling memory
constexpr int MAX_TRAFFIC         = 14;      // Active AI vehicles (measured for PSP 333 MHz)
constexpr int MAX_EVENTS          = 6;       // Simultaneous dynamic road events
constexpr int MAX_PARTICLES       = 96;      // Tire smoke / snow / splashes
constexpr int MAX_PRECIP          = 110;     // Rain / snow streaks
constexpr float ORIGIN_RECENTER_M = 1024.0f; // Keeps float precision < 0.0001 m forever

// Coordinate convention: Right-handed Y-up (X=right, Y=height, Z=forward along +Z initially)
struct Vec2 { float x, y; };
struct Vec3 { float x, y, z; };

// ---------- 18 Distinct Biomes ----------
enum BiomeId : uint8_t {
    BIOME_CONIFEROUS_FOREST = 0,
    BIOME_DECIDUOUS_FOREST,
    BIOME_MIXED_FOREST,
    BIOME_PLAINS,
    BIOME_HILLS,
    BIOME_MOUNTAINS,
    BIOME_CANYON,
    BIOME_SEMI_DESERT,
    BIOME_DRY_STEPPE,
    BIOME_FARMLAND,
    BIOME_SUBURB,
    BIOME_VILLAGE,
    BIOME_INDUSTRIAL,
    BIOME_COASTAL,
    BIOME_LAKESIDE,
    BIOME_RIVER_VALLEY,
    BIOME_WINTER,
    BIOME_ABANDONED,
    BIOME_COUNT
};

// ---------- Structural Road Shapes ----------
enum RoadType : uint8_t {
    RT_STRAIGHT = 0,
    RT_GENTLE_CURVE,
    RT_SHARP_CURVE,
    RT_S_CURVE,
    RT_CLIMB,
    RT_DESCENT,
    RT_HILLY,
    RT_SWITCHBACK,
    RT_BRIDGE,
    RT_TUNNEL,
    RT_INTERSECTION,
    RT_FORK,
    RT_NARROWING,
    RT_DETOUR,
    RT_TOWN_STREET,
    RT_COUNT
};

enum SurfaceKind : uint8_t {
    SURF_ASPHALT = 0,
    SURF_WET_ASPHALT,
    SURF_SNOW,
    SURF_GRAVEL,
    SURF_CONCRETE,
    SURF_COBBLESTONE
};

// ---------- Modular Environment Objects (20 Types) ----------
enum PropType : uint8_t {
    PROP_PINE = 0,
    PROP_OAK,
    PROP_BIRCH,
    PROP_PALM,
    PROP_DEAD_TREE,
    PROP_BUSH,
    PROP_ROCK,
    PROP_CLIFF,
    PROP_GRASS_TUFT,
    PROP_FENCE,
    PROP_HOUSE,
    PROP_FARM_BARN,
    PROP_HANGAR,
    PROP_SHOP,
    PROP_GAS_STATION,
    PROP_MOTEL,
    PROP_BILLBOARD,
    PROP_ROAD_SIGN,
    PROP_STREET_LAMP,
    PROP_POWER_POLE,
    PROP_BUS_STOP,
    PROP_CAFE,
    PROP_TYPE_COUNT
};

// ---------- Dynamic Events (12 Types) ----------
enum EventType : uint8_t {
    EV_NONE = 0,
    EV_ACCIDENT,
    EV_BREAKDOWN,
    EV_ROADWORKS,
    EV_POLICE_PATROL,
    EV_AMBULANCE,
    EV_TRAFFIC_JAM,
    EV_ANIMALS,
    EV_BLOCKED_LANE,
    EV_HAZARD_CARGO,
    EV_UNUSUAL_SCENE,
    EV_FALLEN_OBJECT,
    EV_ROADSIDE_STOP,
    EV_COUNT
};

enum WeatherKind : uint8_t {
    WEATHER_SUNNY = 0,
    WEATHER_CLOUDY,
    WEATHER_RAIN,
    WEATHER_FOG,
    WEATHER_SNOW,
    WEATHER_COUNT
};

enum TimePhase : uint8_t {
    TIME_DAWN = 0,
    TIME_DAY,
    TIME_SUNSET,
    TIME_NIGHT
};

enum TrafficKind : uint8_t {
    TK_CAR = 0,
    TK_TAXI,
    TK_TRUCK,
    TK_VAN,
    TK_BUS,
    TK_EMERGENCY,
    TK_COUNT
};

enum CameraMode : uint8_t {
    CAM_CHASE = 0,
    CAM_LOW_ACTION,
    CAM_HIGH_SCENIC,
    CAM_FREE_ORBIT,
    CAM_COUNT
};

enum SegmentState : uint8_t {
    SEG_FREE = 0,
    SEG_PLANNING,
    SEG_PARAMS,
    SEG_GEOMETRY,
    SEG_PROPS,
    SEG_COLLISION,
    SEG_RENDER_PREP,
    SEG_ACTIVE
};

// ---------- Biome Descriptor ----------
struct BiomeProfile {
    BiomeId id;
    const char* nameRu;
    uint32_t groundColor;
    uint32_t shoulderColor;
    uint32_t fogColor;
    uint32_t foliageA;
    uint32_t foliageB;
    uint32_t cliffColor;
    float terrainAmp;      // Height variation outside road corridor
    float terrainFreq;
    float treeDensity;     // 0..1
    float buildingDensity; // 0..1
    float rockDensity;     // 0..1
    float preferredWidth;  // m
    uint8_t weatherWeights[WEATHER_COUNT]; // Sunny, Cloudy, Rain, Fog, Snow
    bool hasWater;
    bool hasLamps;
    SurfaceKind defaultSurface;
    PropType primaryTree;
    PropType secondaryTree;
};

// ---------- Segment Data ----------
struct RoadSample {
    Vec3 pos;      // Centerline world position (m)
    Vec3 tangent;  // Unit forward tangent
    Vec3 right;    // Unit horizontal right vector
    float halfWidth;
    float bank;    // Subtle superelevation (radians)
    float distFromSegStart;
    float leftTerrainY;
    float rightTerrainY;
    float bump;    // Subtle surface unevenness
};

struct PropInstance {
    bool active;
    PropType type;
    Vec3 pos;
    float yaw;
    float scale;
    uint32_t color;
    uint32_t color2;
    uint8_t lod;
};

struct RoadEvent {
    bool active;
    EventType type;
    uint32_t segId;
    float sPos;      // Distance along segment (m)
    float laneOff;   // Signed lateral offset (m)
    Vec3 pos;
    float yaw;
    float duration;
    float remaining;
    bool blocksLane;
    uint32_t color;
};

struct RoadSegment {
    uint32_t id;
    uint32_t seed;
    SegmentState state;
    bool inUse;

    // Cubic Bezier control points (continuous C1 across segment boundaries!)
    Vec3 p0, p1, p2, p3;
    Vec3 startTangent;
    Vec3 endTangent;
    float startHalfWidth;
    float endHalfWidth;
    float length;
    float cumulativeStartDist; // Exact 1D distance from trip start

    RoadType roadType;
    BiomeId biome;
    BiomeId prevBiome;
    float biomeBlend; // 0 = prevBiome, 1 = biome
    SurfaceKind surface;
    WeatherKind localWeather;
    EventType eventType;
    float curvatureMax;
    float slopeMax;
    float propDensity;
    uint32_t paletteHash;
    bool isTunnel;
    bool isBridge;
    bool hasGuardrail;
    bool hasCrossroad;
    bool hasFork;
    bool hasLamps;
    bool isFallback;

    RoadSample samples[SEG_SAMPLES];
    PropInstance props[MAX_SEG_PROPS];
    int propCount;
    RoadEvent event;

    // Bounding box (world coordinates, updated on floating-origin shift)
    Vec3 bboxMin, bboxMax;
};

// ---------- Anti-Repeat History Entry ----------
struct HistoryEntry {
    BiomeId biome;
    RoadType roadType;
    uint8_t floraHash;
    uint8_t densityBin;
    uint8_t colorBin;
    uint8_t infraMask;
    WeatherKind weather;
    EventType eventType;
};

// ---------- Vehicle & Suspension ----------
struct WheelState {
    float compression;     // 0..1
    float prevCompression;
    float velocity;
    float groundY;
    float spinAngle;
    bool grounded;
};

struct VehicleState {
    Vec3 pos;
    Vec3 vel;
    float speed;           // m/s
    float heading;         // yaw (radians, 0 = +Z)
    float angularVel;
    float steerAngle;
    float accel;
    float throttle;
    float brake;
    float pitch;           // rad (nose dip on brake)
    float roll;            // rad (body lean in turn)
    float rideHeight;      // m
    float verticalVel;
    float rpm;             // 0..1
    int8_t gear;           // -1, 1..6
    float damage;          // 0..100
    float offRoadFactor;   // 0 = asphalt, 1 = off-road
    bool braking;
    bool lightsOn;
    WheelState wheels[4];  // FL, FR, RL, RR
};

struct TrafficCar {
    bool active;
    uint16_t id;
    TrafficKind kind;
    Vec3 pos;
    float heading;
    float speed;
    float targetSpeed;
    float laneOff;         // + = right lane, - = oncoming left lane
    float targetLaneOff;
    float length, width, height;
    uint32_t color, color2;
    float distAlongRoad;   // 1D cumulative distance along streamed route
    int8_t direction;      // +1 same way, -1 oncoming
    bool braking;
    bool siren;
    float sirenPhase;
    float overtakeTimer;
    float driverAggression;  // 0 = cautious, 1 = assertive; stable per vehicle
    float reactionTime;     // Following-distance response time in seconds
};

struct Particle {
    bool active;
    uint8_t kind; // 0=smoke, 1=dust, 2=spark
    Vec3 pos;
    Vec3 vel;
    float life, maxLife, size;
    uint32_t color;
};

struct PrecipDrop {
    float x, y, z, speed;
};

struct LightingState {
    uint32_t skyTop;
    uint32_t skyHorizon;
    uint32_t fogColor;
    float fogNear;
    float fogFar;
    float ambient;         // 0.35..1.0
    bool lampsOn;
    bool headlightsOn;
    const char* phaseNameRu;
};

struct GameSettings {
    bool autopilot;        // Bot drives by default; false = manual player driving
    float analogSens;      // 0.5..2.0
    float camDist;         // 6.5..14.0 m
    float camHeight;       // 2.2..6.5 m
    float masterVolume;    // 0.0..1.0
    bool paused;
    int menuIndex;
};

struct AudioFlags {
    bool horn;
    bool bump;
    bool thunder;
    bool eventChime;
    float passbyVol;
    float sirenVol;
};

struct MemoryStats {
    uint32_t ramStaticBytes;
    uint32_t ramPoolBytes;
    uint32_t ramArenaUsed;
    uint32_t ramArenaCap;
    uint32_t vramUsedBytes;
    uint32_t vramCapBytes;
};

struct PerfStats {
    int fps;
    float frameMs;
    float genMs;
    float physicsMs;
    float renderMs;
    int drawCalls;
    int vertices;
    int triangles;
    int activeProps;
    int activeTraffic;
    int activeEvents;
};

} // namespace ir
