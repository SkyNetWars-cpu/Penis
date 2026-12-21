import { Crosswalk, DistrictId, RoadEdge, RoadNode, SurfaceType } from './types';

export class RoadNetwork {
  public nodes: Map<string, RoadNode> = new Map();
  public edges: Map<string, RoadEdge> = new Map();
  public nodeList: RoadNode[] = [];
  public edgeList: RoadEdge[] = [];
  public crosswalks: Crosswalk[] = [];

  public addNode(node: Omit<RoadNode, 'outEdges' | 'inEdges'>): RoadNode {
    const full: RoadNode = {
      ...node,
      outEdges: [],
      inEdges: [],
      lightAxis: 'ns',
      lightPhase: 0,
      lightTimer: node.phaseOffset,
    };
    this.nodes.set(full.id, full);
    this.nodeList.push(full);
    return full;
  }

  public addDirectedEdge(opts: {
    id: string;
    from: string;
    to: string;
    roadWidth: number;
    lanes: number;
    oneWay: boolean;
    surface: SurfaceType;
    speedLimit: number;
    district: DistrictId;
    isBridge?: boolean;
    isRoundabout?: boolean;
    laneOffset: number;
    hasCrosswalkStart?: boolean;
    hasCrosswalkEnd?: boolean;
  }): RoadEdge | null {
    const n1 = this.nodes.get(opts.from);
    const n2 = this.nodes.get(opts.to);
    if (!n1 || !n2) return null;

    const dx = n2.x - n1.x;
    const dy = n2.y - n1.y;
    const length = Math.hypot(dx, dy);
    if (length < 1) return null;
    const dirX = dx / length;
    const dirY = dy / length;
    // Right-hand perpendicular vector in screen coords (y down):
    // Forward = (dirX, dirY), Right = (-dirY, dirX)
    const rx = -dirY;
    const ry = dirX;

    const ax = n1.x + rx * opts.laneOffset;
    const ay = n1.y + ry * opts.laneOffset;
    const bx = n2.x + rx * opts.laneOffset;
    const by = n2.y + ry * opts.laneOffset;

    const edge: RoadEdge = {
      id: opts.id,
      from: opts.from,
      to: opts.to,
      ax,
      ay,
      bx,
      by,
      cx1: n1.x,
      cy1: n1.y,
      cx2: n2.x,
      cy2: n2.y,
      length,
      dirX,
      dirY,
      heading: Math.atan2(dirY, dirX),
      roadWidth: opts.roadWidth,
      lanes: opts.lanes,
      oneWay: opts.oneWay,
      surface: opts.surface,
      speedLimit: opts.speedLimit,
      district: opts.district,
      isBridge: Boolean(opts.isBridge),
      isRoundabout: Boolean(opts.isRoundabout),
      blockedUntil: 0,
      congestionCost: 0,
      hasCrosswalkStart: Boolean(opts.hasCrosswalkStart),
      hasCrosswalkEnd: Boolean(opts.hasCrosswalkEnd),
    };

    this.edges.set(edge.id, edge);
    this.edgeList.push(edge);
    n1.outEdges.push(edge.id);
    n2.inEdges.push(edge.id);
    return edge;
  }

  public addRoadSegment(opts: {
    a: string;
    b: string;
    roadWidth: number;
    oneWay?: boolean;
    surface: SurfaceType;
    speedLimit: number;
    district: DistrictId;
    isBridge?: boolean;
    hasCrosswalk?: boolean;
  }): void {
    const oneWay = Boolean(opts.oneWay);
    const laneOffset = oneWay ? 0 : opts.roadWidth * 0.23;
    const lanes = oneWay ? 1 : opts.roadWidth >= 78 ? 2 : 1;

    this.addDirectedEdge({
      id: `${opts.a}->${opts.b}`,
      from: opts.a,
      to: opts.b,
      roadWidth: opts.roadWidth,
      lanes,
      oneWay,
      surface: opts.surface,
      speedLimit: opts.speedLimit,
      district: opts.district,
      isBridge: opts.isBridge,
      laneOffset,
      hasCrosswalkStart: opts.hasCrosswalk,
      hasCrosswalkEnd: opts.hasCrosswalk,
    });

    if (!oneWay) {
      this.addDirectedEdge({
        id: `${opts.b}->${opts.a}`,
        from: opts.b,
        to: opts.a,
        roadWidth: opts.roadWidth,
        lanes,
        oneWay: false,
        surface: opts.surface,
        speedLimit: opts.speedLimit,
        district: opts.district,
        isBridge: opts.isBridge,
        laneOffset,
        hasCrosswalkStart: opts.hasCrosswalk,
        hasCrosswalkEnd: opts.hasCrosswalk,
      });
    }
  }

  public buildCrosswalks(): void {
    this.crosswalks = [];
    const seen = new Set<string>();
    for (const node of this.nodeList) {
      if (!node.hasTrafficLight || node.isRoundabout) continue;
      for (const eid of node.outEdges) {
        const e = this.edges.get(eid);
        if (!e || e.isBridge || e.isRoundabout || e.length < 150) continue;
        const axis: 'ns' | 'ew' = Math.abs(e.dirX) > Math.abs(e.dirY) ? 'ew' : 'ns';
        const key = `${node.id}_${Math.round(e.dirX * 10)}_${Math.round(e.dirY * 10)}`;
        if (seen.has(key)) continue;
        seen.add(key);

        const dist = e.roadWidth * 0.56 + 18;
        const cx = node.x + e.dirX * dist;
        const cy = node.y + e.dirY * dist;
        const nx = -e.dirY;
        const ny = e.dirX;
        const half = e.roadWidth * 0.48;
        this.crosswalks.push({
          x1: cx - nx * half,
          y1: cy - ny * half,
          x2: cx + nx * half,
          y2: cy + ny * half,
          cx,
          cy,
          nx,
          ny,
          nodeId: node.id,
          axis,
          width: e.roadWidth * 0.96,
        });
      }
    }
  }

  public updateLights(dt: number): void {
    // Realistic 4-phase intersection cycle:
    // 0: NS green (10s), 1: NS yellow (2.2s), 2: EW green (10s), 3: EW yellow (2.2s)
    const durations = [9.5, 2.2, 9.5, 2.2];
    for (let i = 0; i < this.nodeList.length; i++) {
      const n = this.nodeList[i];
      if (!n.hasTrafficLight) continue;
      let timer = (n.lightTimer ?? 0) + dt;
      let phase = (n.lightPhase ?? 0) as 0 | 1 | 2 | 3;
      while (timer >= durations[phase]) {
        timer -= durations[phase];
        phase = ((phase + 1) % 4) as 0 | 1 | 2 | 3;
      }
      n.lightTimer = timer;
      n.lightPhase = phase;
    }
  }

  public getLightStateForEdge(edge: RoadEdge): 'green' | 'yellow' | 'red' {
    const target = this.nodes.get(edge.to);
    if (!target || !target.hasTrafficLight) return 'green';
    const isEW = Math.abs(edge.dirX) > Math.abs(edge.dirY);
    const phase = target.lightPhase ?? 0;
    if (isEW) {
      if (phase === 2) return 'green';
      if (phase === 3) return 'yellow';
      return 'red';
    } else {
      if (phase === 0) return 'green';
      if (phase === 1) return 'yellow';
      return 'red';
    }
  }

  public isCrosswalkGreenForPed(crosswalk: Crosswalk): boolean {
    const node = this.nodes.get(crosswalk.nodeId);
    if (!node || !node.hasTrafficLight) return true;
    const phase = node.lightPhase ?? 0;
    // Pedestrians crossing an EW road walk parallel to NS traffic
    if (crosswalk.axis === 'ew') return phase === 0;
    return phase === 2;
  }

  public blockEdge(
    edgeId: string,
    durationSec: number,
    simTime: number,
    reason: 'accident' | 'roadworks' | 'breakdown' | 'police',
  ): void {
    const edge = this.edges.get(edgeId);
    if (!edge) return;
    edge.blockedUntil = Math.max(edge.blockedUntil, simTime + durationSec);
    edge.blockedReason = reason;
  }

  public isEdgeBlocked(edge: RoadEdge, simTime: number): boolean {
    return edge.blockedUntil > simTime;
  }

  public decayCongestion(dt: number): void {
    for (let i = 0; i < this.edgeList.length; i++) {
      this.edgeList[i].congestionCost = Math.max(0, this.edgeList[i].congestionCost - dt * 15);
    }
  }

  public findClosestEdge(x: number, y: number): RoadEdge | null {
    let best: RoadEdge | null = null;
    let bestDist = Infinity;
    for (let i = 0; i < this.edgeList.length; i++) {
      const e = this.edgeList[i];
      const vx = e.bx - e.ax;
      const vy = e.by - e.ay;
      const lenSq = vx * vx + vy * vy || 1;
      const t = Math.max(0, Math.min(1, ((x - e.ax) * vx + (y - e.ay) * vy) / lenSq));
      const px = e.ax + vx * t;
      const py = e.ay + vy * t;
      const d = (x - px) ** 2 + (y - py) ** 2;
      if (d < bestDist) {
        bestDist = d;
        best = e;
      }
    }
    return best;
  }

  public getRandomNode(predicate?: (n: RoadNode) => boolean): RoadNode {
    const pool = predicate ? this.nodeList.filter(predicate) : this.nodeList;
    return pool[Math.floor(Math.random() * pool.length)] ?? this.nodeList[0];
  }
}
