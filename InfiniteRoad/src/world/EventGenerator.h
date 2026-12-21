#pragma once
#include "../Types.h"
#include "../core/Math.h"

namespace ir {

class EventGenerator {
public:
    void reset();
    EventType maybeSpawnEvent(RoadSegment& seg, Rng& rng);
    void update(float dt);

private:
    float cooldownPerType_[EV_COUNT]{};
    EventType lastEvent_ = EV_NONE;
};

} // namespace ir
