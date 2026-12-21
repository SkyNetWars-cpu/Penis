#pragma once
#include "types.h"
#include "MathUtil.h"

namespace ac {

class PassengerSystem {
public:
    PassengerOrder generate(const PointOfInterest* pois, int poiCount, TimePhase phase,
                            uint8_t comfortLvl, uint8_t capacityLvl, FastRng& rng) const;
};

} // namespace ac
