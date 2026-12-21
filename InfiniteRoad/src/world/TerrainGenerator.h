#pragma once
#include "../Types.h"
#include "BiomeGenerator.h"

namespace ir {

class TerrainGenerator {
public:
    float sampleWorldHeight(float x, float z, const BiomeProfile& prevB, const BiomeProfile& curB,
                            float blend, uint32_t seed) const;

    // Generates terrain elevations conforming smoothly to road corridor (zero road clipping!)
    void populateSegmentTerrain(RoadSegment& seg, const BiomeGenerator& biomes) const;
};

} // namespace ir
