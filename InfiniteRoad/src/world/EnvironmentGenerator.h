#pragma once
#include "../Types.h"
#include "../core/Math.h"
#include "BiomeGenerator.h"

namespace ir {

class EnvironmentGenerator {
public:
    void populateProps(RoadSegment& seg, const BiomeGenerator& biomes, Rng& rng) const;
};

} // namespace ir
