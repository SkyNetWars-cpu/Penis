#pragma once
#include "RoadNetwork.h"

namespace ac {

class NavigationSystem {
public:
    int findRoute(const RoadNetwork& net, int startNode, int goalNode, float simTime,
                  int* outEdges, int maxOut, bool avoidBlocked = true, bool smartReroute = true) const;

    bool hasBlockedEdgeAhead(const RoadNetwork& net, const int* route, int routeLen,
                             int curIdx, float simTime, int lookahead = 4) const;
};

} // namespace ac
