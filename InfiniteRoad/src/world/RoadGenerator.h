#pragma once
#include "../Types.h"
#include "../core/Math.h"
#include "BiomeGenerator.h"
#include "AntiRepeatSystem.h"

namespace ir {

class RoadGenerator {
public:
    void planSegment(RoadSegment& seg, uint32_t segId, uint32_t baseSeed,
                     const Vec3& startPos, const Vec3& startTangent, float startHalfW,
                     float cumStartDist, BiomeId prevBiome, BiomeId curBiome,
                     int segmentsInBiome, const BiomeGenerator& biomes,
                     const AntiRepeatSystem& antiRepeat, Rng& rng) const;

    void buildGeometry(RoadSegment& seg, const BiomeGenerator& biomes) const;
    void buildFallback(RoadSegment& seg, uint32_t segId, const Vec3& startPos,
                       const Vec3& startTangent, float startHalfW, float cumStartDist,
                       BiomeId biome, const BiomeGenerator& biomes) const;
};

} // namespace ir
