import { NavigationSystem } from './NavigationSystem';
import { RoadNetwork } from './RoadNetwork';
import { TrafficRules } from './TrafficRules';
import { Pedestrian, RoadEdge, Vehicle } from './types';

function angleDiff(a: number, b: number): number {
  let d = b - a;
  while (d > Math.PI) d -= Math.PI * 2;
  while (d < -Math.PI) d += Math.PI * 2;
  return d;
}

export interface AIControlOutput {
  throttle: number;
  brake: number;
  steer: number;
  stoppedAtRed: boolean;
  yieldedToPed: boolean;
  blockedByTraffic: boolean;
  reachedRouteEnd: boolean;
  rerouted: boolean;
  wantsHonk: boolean;
}

export class VehicleAI {
  private rules = new TrafficRules();

  public computeControls(
    v: Vehicle,
    dt: number,
    network: RoadNetwork,
    nav: NavigationSystem,
    nearbyVehicles: Vehicle[],
    pedestrians: Pedestrian[],
    weatherSafety: number,
    simTime: number,
    customSpeedMult = 1.0,
    pullOverPoint?: { x: number; y: number } | null,
    forceStop = false,
  ): AIControlOutput {
    const out: AIControlOutput = {
      throttle: 0,
      brake: 0,
      steer: 0,
      stoppedAtRed: false,
      yieldedToPed: false,
      blockedByTraffic: false,
      reachedRouteEnd: false,
      rerouted: false,
      wantsHonk: false,
    };

    if (forceStop || v.incidentState === 'broken' || v.incidentState === 'crashed' || v.incidentState === 'pulled_over') {
      out.brake = 0.85;
      if (v.incidentState === 'broken' || v.incidentState === 'crashed') {
        v.blinker = 'hazard';
      }
      return out;
    }

    if (v.atBusStopTimer > 0) {
      v.atBusStopTimer -= dt;
      out.brake = 0.7;
      v.blinker = 'right';
      return out;
    }

    v.rerouteCooldown = Math.max(0, v.rerouteCooldown - dt);
    v.honkCooldown = Math.max(0, v.honkCooldown - dt);

    const edge = v.currentEdgeId ? network.edges.get(v.currentEdgeId) : null;
    if (!edge) {
      out.brake = 0.4;
      out.reachedRouteEnd = true;
      return out;
    }

    // Dynamic rerouting if blocked road ahead on route!
    if (
      v.rerouteCooldown <= 0 &&
      v.routeEdgeIds.length > v.routeIndex + 1 &&
      nav.hasBlockedEdgeAhead(network, v.routeEdgeIds, v.routeIndex, simTime, 4)
    ) {
      const destEdge = network.edges.get(v.routeEdgeIds[v.routeEdgeIds.length - 1]);
      if (destEdge) {
        const newRoute = nav.findRoute(network, edge.to, destEdge.to, simTime, {
          avoidBlocked: true,
          smartReroute: true,
        });
        if (newRoute.length > 0) {
          v.routeEdgeIds = [edge.id, ...newRoute];
          v.routeIndex = 0;
          v.rerouteCooldown = 6;
          out.rerouted = true;
        }
      }
    }

    const nextEdgeId =
      v.routeIndex + 1 < v.routeEdgeIds.length ? v.routeEdgeIds[v.routeIndex + 1] : null;
    const nextEdge: RoadEdge | null = nextEdgeId ? (network.edges.get(nextEdgeId) ?? null) : null;

    // Progress along current edge
    const proj = (v.phys.x - edge.ax) * edge.dirX + (v.phys.y - edge.ay) * edge.dirY;
    const distToEdgeEnd = edge.length - proj;

    // Advance to next edge when nearing the end
    if (distToEdgeEnd < 18) {
      if (nextEdge) {
        v.currentEdgeId = nextEdge.id;
        v.routeIndex++;
        // Check if bus stops at a curb spot
        if (v.kind === 'bus' && Math.random() < 0.12 && !nextEdge.isBridge && !nextEdge.isRoundabout) {
          v.atBusStopTimer = 3.2;
        }
      } else {
        out.reachedRouteEnd = true;
      }
    }

    // Compute lateral lane offset (shift slightly around blocked lane)
    if (network.isEdgeBlocked(edge, simTime)) {
      v.targetLaneOffset = edge.oneWay ? 10 : 8;
    } else if (v.personality === 'weaver' && v.isPlayerTaxi !== true && Math.sin(simTime * 0.4 + v.phys.x * 0.01) > 0.85) {
      v.targetLaneOffset = -6;
    } else {
      v.targetLaneOffset = 0;
    }
    v.laneOffset += (v.targetLaneOffset - v.laneOffset) * Math.min(1, dt * 3.5);

    const activeEdge = v.currentEdgeId ? (network.edges.get(v.currentEdgeId) ?? edge) : edge;
    const activeProj = Math.max(
      0,
      Math.min(activeEdge.length, (v.phys.x - activeEdge.ax) * activeEdge.dirX + (v.phys.y - activeEdge.ay) * activeEdge.dirY),
    );
    const activeDistToEnd = activeEdge.length - activeProj;

    // Pure-pursuit lookahead target
    const lookaheadDist = Math.max(40, Math.min(95, v.phys.speed * 0.55 + 36));
    let targetX = activeEdge.ax + activeEdge.dirX * Math.min(activeEdge.length, activeProj + lookaheadDist);
    let targetY = activeEdge.ay + activeEdge.dirY * Math.min(activeEdge.length, activeProj + lookaheadDist);

    const rx = -activeEdge.dirY;
    const ry = activeEdge.dirX;
    targetX += rx * v.laneOffset;
    targetY += ry * v.laneOffset;

    if (activeProj + lookaheadDist > activeEdge.length && nextEdge) {
      const rem = Math.min(nextEdge.length, activeProj + lookaheadDist - activeEdge.length);
      targetX = nextEdge.ax + nextEdge.dirX * rem;
      targetY = nextEdge.ay + nextEdge.dirY * rem;
    }

    if (pullOverPoint && activeDistToEnd < 110) {
      targetX = pullOverPoint.x;
      targetY = pullOverPoint.y;
    }

    // Turn signals based on upcoming heading change
    if (nextEdge && activeDistToEnd < 130 && !activeEdge.isRoundabout) {
      const diff = angleDiff(activeEdge.heading, nextEdge.heading);
      if (diff > 0.42) v.blinker = 'right';
      else if (diff < -0.42) v.blinker = 'left';
      else if (v.blinker !== 'hazard') v.blinker = 'none';
    } else if (pullOverPoint) {
      v.blinker = 'right';
    } else if (v.blinker !== 'hazard') {
      v.blinker = 'none';
    }

    // Steering angle
    const desiredHeading = Math.atan2(targetY - v.phys.y, targetX - v.phys.x);
    const headingError = angleDiff(v.phys.heading, desiredHeading);
    out.steer = Math.max(-0.56, Math.min(0.56, headingError * 1.48));

    // Speed regulation via TrafficRules
    const ignoreRed =
      v.sirenActive && (v.kind === 'ambulance' || v.kind === 'fire' || v.kind === 'police');
    const rule = this.rules.computeAllowedSpeed(
      v,
      activeEdge,
      nextEdge,
      network,
      activeDistToEnd,
      nearbyVehicles,
      pedestrians,
      weatherSafety,
      simTime,
      ignoreRed,
    );

    out.stoppedAtRed = rule.stoppedAtRed;
    out.yieldedToPed = rule.yieldedToPed;
    out.blockedByTraffic = rule.blockedByTraffic;

    let goalSpeed = rule.targetSpeed * customSpeedMult;
    if (pullOverPoint) {
      const distPull = Math.hypot(pullOverPoint.x - v.phys.x, pullOverPoint.y - v.phys.y);
      goalSpeed = Math.min(goalSpeed, Math.max(0, (distPull - 8) * 1.35));
    }

    const speedErr = goalSpeed - v.phys.speed;
    if (speedErr > 6) {
      out.throttle = Math.min(1, 0.25 + speedErr / 95);
      out.brake = 0;
    } else if (speedErr < -8) {
      out.throttle = 0;
      out.brake = Math.min(1, Math.abs(speedErr) / 78);
    } else {
      out.throttle = goalSpeed > 6 ? 0.14 : 0;
      out.brake = goalSpeed <= 4 ? 0.55 : 0;
    }

    // Stuck recovery & occasional horn honk (aggressive/nervous drivers honk in jams!)
    if (v.phys.speed < 8 && !out.stoppedAtRed && !out.yieldedToPed && !pullOverPoint) {
      v.stuckTimer += dt;
      if (v.stuckTimer > 3.2 && v.honkCooldown <= 0 && (v.personality === 'aggressive' || v.personality === 'nervous')) {
        out.wantsHonk = true;
        v.honkCooldown = 9 + Math.random() * 10;
      }
      if (v.stuckTimer > 9.5) {
        // Gentle nudge onto next edge to avoid rare deadlock
        if (nextEdge) {
          v.currentEdgeId = nextEdge.id;
          v.routeIndex++;
        } else {
          out.reachedRouteEnd = true;
        }
        v.stuckTimer = 0;
      }
    } else {
      v.stuckTimer = Math.max(0, v.stuckTimer - dt * 2);
    }

    return out;
  }
}
