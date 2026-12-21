#pragma once
#include "RoadNetwork.h"
#include "types.h"

namespace ac {

struct RuleResult {
    float targetSpeed;
    bool blockedByTraffic;
    bool yieldedToPed;
    bool stoppedAtRed;
};

class TrafficRules {
public:
    RuleResult evaluate(const Vehicle& v, const RoadEdge& edge, const RoadEdge* nextEdge,
                        const RoadNetwork& net, float distEnd,
                        const Vehicle* allVehicles, const int* nearIdx, int nearCount,
                        const Pedestrian* peds, int pedCount,
                        float weatherSafety, float simTime, bool ignoreRed) const;
};

} // namespace ac
