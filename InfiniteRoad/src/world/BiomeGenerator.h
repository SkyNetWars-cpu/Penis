#pragma once
#include "../Types.h"
#include "../core/Math.h"

namespace ir {

class BiomeGenerator {
public:
    void init();
    const BiomeProfile& get(BiomeId id) const;
    BiomeId pickNextBiome(BiomeId current, int segmentsInBiome, Rng& rng) const;
    WeatherKind rollWeatherForBiome(BiomeId id, WeatherKind current, Rng& rng) const;
    bool areNeighbors(BiomeId a, BiomeId b) const;

private:
    BiomeProfile profiles_[BIOME_COUNT]{};
};

} // namespace ir
