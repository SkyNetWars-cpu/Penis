#include "NavigationSystem.h"
#include "MathUtil.h"

namespace ac {

int NavigationSystem::findRoute(const RoadNetwork& net, int startNode, int goalNode, float simTime,
                                int* outEdges, int maxOut, bool avoidBlocked, bool smartReroute) const {
    if (startNode < 0 || goalNode < 0 || startNode == goalNode || maxOut <= 0) return 0;

    float gScore[MAX_NODES];
    float fScore[MAX_NODES];
    int cameEdge[MAX_NODES];
    int cameNode[MAX_NODES];
    bool open[MAX_NODES];
    bool closed[MAX_NODES];

    for (int i = 0; i < net.nodeCount; ++i) {
        gScore[i] = 1e20f;
        fScore[i] = 1e20f;
        cameEdge[i] = -1;
        cameNode[i] = -1;
        open[i] = false;
        closed[i] = false;
    }

    const RoadNode& goal = net.nodes[goalNode];
    gScore[startNode] = 0.0f;
    fScore[startNode] = distf(net.nodes[startNode].x, net.nodes[startNode].y, goal.x, goal.y) / 170.0f;
    open[startNode] = true;

    int iter = 0;
    while (iter++ < 220) {
        int cur = -1;
        float bestF = 1e20f;
        for (int i = 0; i < net.nodeCount; ++i) {
            if (open[i] && fScore[i] < bestF) {
                bestF = fScore[i];
                cur = i;
            }
        }
        if (cur < 0) break;
        if (cur == goalNode) {
            int tmp[MAX_NODES];
            int count = 0;
            int n = goalNode;
            while (n != startNode && count < MAX_NODES) {
                int e = cameEdge[n];
                int p = cameNode[n];
                if (e < 0 || p < 0) break;
                tmp[count++] = e;
                n = p;
            }
            int outN = (count < maxOut) ? count : maxOut;
            for (int i = 0; i < outN; ++i) outEdges[i] = tmp[count - 1 - i];
            return outN;
        }
        open[cur] = false;
        closed[cur] = true;

        const RoadNode& cn = net.nodes[cur];
        for (int k = 0; k < cn.outCount; ++k) {
            int eid = cn.outEdges[k];
            const RoadEdge& e = net.edges[eid];
            if (closed[e.to]) continue;

            float cost = e.length / ((e.speedLimit > 80.0f) ? e.speedLimit : 80.0f);
            if (e.surface == SURF_COBBLE) cost *= 1.18f;
            if (smartReroute) cost += e.congestion * 1.15f;
            if (avoidBlocked && net.isEdgeBlocked(eid, simTime)) cost += 280.0f;

            float tentG = gScore[cur] + cost;
            if (tentG < gScore[e.to]) {
                cameEdge[e.to] = eid;
                cameNode[e.to] = cur;
                gScore[e.to] = tentG;
                fScore[e.to] = tentG + distf(net.nodes[e.to].x, net.nodes[e.to].y, goal.x, goal.y) / 170.0f;
                open[e.to] = true;
            }
        }
    }
    return 0;
}

bool NavigationSystem::hasBlockedEdgeAhead(const RoadNetwork& net, const int* route, int routeLen,
                                           int curIdx, float simTime, int lookahead) const {
    int end = curIdx + lookahead;
    if (end > routeLen) end = routeLen;
    for (int i = curIdx + 1; i < end; ++i) {
        if (i >= 0 && net.isEdgeBlocked(route[i], simTime)) return true;
    }
    return false;
}

} // namespace ac
