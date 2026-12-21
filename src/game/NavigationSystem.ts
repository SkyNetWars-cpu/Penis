import { RoadNetwork } from './RoadNetwork';

export class NavigationSystem {
  public findRoute(
    network: RoadNetwork,
    startNodeId: string,
    goalNodeId: string,
    simTime: number,
    options?: {
      avoidBlocked?: boolean;
      smartReroute?: boolean;
    },
  ): string[] {
    if (startNodeId === goalNodeId) return [];
    const startNode = network.nodes.get(startNodeId);
    const goalNode = network.nodes.get(goalNodeId);
    if (!startNode || !goalNode) return [];

    const avoidBlocked = options?.avoidBlocked ?? true;
    const smartReroute = options?.smartReroute ?? true;

    const gScore = new Map<string, number>();
    const fScore = new Map<string, number>();
    const cameFromEdge = new Map<string, string>();
    const cameFromNode = new Map<string, string>();
    const openSet = new Set<string>([startNodeId]);
    const closedSet = new Set<string>();

    const heuristic = (nodeId: string): number => {
      const n = network.nodes.get(nodeId);
      if (!n) return 0;
      return Math.hypot(goalNode.x - n.x, goalNode.y - n.y) / 170;
    };

    gScore.set(startNodeId, 0);
    fScore.set(startNodeId, heuristic(startNodeId));

    let iterations = 0;
    while (openSet.size > 0 && iterations++ < 400) {
      // Pick lowest fScore node
      let current = '';
      let bestF = Infinity;
      for (const id of openSet) {
        const f = fScore.get(id) ?? Infinity;
        if (f < bestF) {
          bestF = f;
          current = id;
        }
      }

      if (current === goalNodeId) {
        const route: string[] = [];
        let curr = goalNodeId;
        while (curr !== startNodeId) {
          const eid = cameFromEdge.get(curr);
          const prev = cameFromNode.get(curr);
          if (!eid || !prev) break;
          route.push(eid);
          curr = prev;
        }
        route.reverse();
        return route;
      }

      openSet.delete(current);
      closedSet.add(current);

      const currentNode = network.nodes.get(current);
      if (!currentNode) continue;

      for (const eid of currentNode.outEdges) {
        const edge = network.edges.get(eid);
        if (!edge) continue;
        if (closedSet.has(edge.to)) continue;

        let travelTime = edge.length / Math.max(80, edge.speedLimit);
        if (edge.surface === 'cobble') travelTime *= 1.15;
        if (smartReroute) {
          travelTime += edge.congestionCost * 0.08;
        }
        if (avoidBlocked && network.isEdgeBlocked(edge, simTime)) {
          travelTime += 45; // Heavy penalty => autopilot searches alternative route!
        }

        const tentativeG = (gScore.get(current) ?? Infinity) + travelTime;
        if (tentativeG < (gScore.get(edge.to) ?? Infinity)) {
          cameFromEdge.set(edge.to, eid);
          cameFromNode.set(edge.to, current);
          gScore.set(edge.to, tentativeG);
          fScore.set(edge.to, tentativeG + heuristic(edge.to));
          openSet.add(edge.to);
        }
      }
    }

    return [];
  }

  public hasBlockedEdgeAhead(
    network: RoadNetwork,
    routeEdgeIds: string[],
    currentIndex: number,
    simTime: number,
    lookahead = 4,
  ): boolean {
    const end = Math.min(routeEdgeIds.length, currentIndex + lookahead);
    for (let i = Math.max(0, currentIndex + 1); i < end; i++) {
      const e = network.edges.get(routeEdgeIds[i]);
      if (e && network.isEdgeBlocked(e, simTime)) return true;
    }
    return false;
  }
}
