#pragma once
#include "../Types.h"
#include "../core/Math.h"
#include "BiomeGenerator.h"
#include "AntiRepeatSystem.h"
#include "RoadGenerator.h"
#include "TerrainGenerator.h"
#include "RoadMeshBuilder.h"
#include "EnvironmentGenerator.h"
#include "EventGenerator.h"

namespace ir {

struct RoadQueryResult {
    bool valid;
    int segPoolIdx;
    int sampleIdx;
    Vec3 roadCenter;
    Vec3 tangent;
    Vec3 right;
    float signedLat;    // + right, - left
    float halfWidth;
    float roadY;
    float terrainY;
    float distAlongTrip;
    float curvature;
    float bump;
    BiomeId biome;
    SurfaceKind surface;
    bool isBridge;
    bool isTunnel;
};

class WorldStreamer {
public:
    static constexpr int SEGMENTS_AHEAD = 15;  // ~2.7-3.2 km ahead
    static constexpr int SEGMENTS_BEHIND = 3;  // ~540 m behind camera

    void init(uint32_t worldSeed);
    void update(const Vec3& playerPos, float playerTripDist, float dt);

    // Floating-origin shift keeps float precision razor-sharp even after 100,000+ km!
    void shiftOrigin(float dx, float dz);

    // Queries
    RoadQueryResult queryClosest(const Vec3& pos) const;
    RoadQueryResult queryAtDistance(float tripDist) const;
    const RoadSegment* getSegment(int poolIdx) const;
    int getPoolSize() const { return MAX_ACTIVE_SEGMENTS; }
    int getActiveCount() const;
    int getTotalGenerated() const { return static_cast<int>(nextSegId_); }
    BiomeId getCurrentBiome() const { return currentBiome_; }
    const BiomeGenerator& getBiomes() const { return biomes_; }
    const AntiRepeatSystem& getAntiRepeat() const { return antiRepeat_; }

    double originOffsetX = 0.0;
    double originOffsetZ = 0.0;

    RoadSegment pool[MAX_ACTIVE_SEGMENTS]{};

private:
    uint32_t worldSeed_ = 20261221u;
    Rng rng_;
    BiomeGenerator biomes_;
    AntiRepeatSystem antiRepeat_;
    RoadGenerator roadGen_;
    TerrainGenerator terrainGen_;
    RoadMeshBuilder meshBuilder_;
    EnvironmentGenerator envGen_;
    EventGenerator eventGen_;

    uint32_t nextSegId_ = 0;
    Vec3 frontierPos_{0.0f, 0.0f, -120.0f};
    Vec3 frontierTangent_{0.0f, 0.0f, 1.0f};
    float frontierHalfW_ = 5.5f;
    float frontierCumDist_ = -120.0f;
    BiomeId currentBiome_ = BIOME_CONIFEROUS_FOREST;
    BiomeId prevBiome_ = BIOME_CONIFEROUS_FOREST;
    int segmentsInBiome_ = 0;
    int currentWeatherHold_ = 0;

    int allocFreeSlot() const;
    void advanceSegmentFSM(RoadSegment& seg);
    void spawnNextSegment(bool immediate);
    void recycleOldSegments(float playerTripDist);
};

} // namespace ir
