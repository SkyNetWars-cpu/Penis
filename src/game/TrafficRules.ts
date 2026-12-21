import { RoadNetwork } from './RoadNetwork';
import { Pedestrian, RoadEdge, Vehicle } from './types';

function angleDiff(a: number, b: number): number {
  let d = b - a;
  while (d > Math.PI) d -= Math.PI * 2;
  while (d < -Math.PI) d += Math.PI * 2;
  return d;
}

export class TrafficRules {
  public computeAllowedSpeed(
    v: Vehicle,
    edge: RoadEdge,
    nextEdge: RoadEdge | null,
    network: RoadNetwork,
    distToEdgeEnd: number,
    nearbyVehicles: Vehicle[],
    pedestrians: Pedestrian[],
    weatherSafety: number,
    simTime: number,
    ignoreRedForEmergency: boolean,
  ): { targetSpeed: number; blockedByTraffic: boolean; yieldedToPed: boolean; stoppedAtRed: boolean } {
    let baseLimit = edge.speedLimit * v.desiredSpeedFactor * weatherSafety;
    if (v.isPlayerTaxi && v.sirenActive) baseLimit *= 1.15;
    if (ignoreRedForEmergency) baseLimit *= 1.32;

    let targetSpeed = Math.min(v.maxSpeed, baseLimit);
    let blockedByTraffic = false;
    let yieldedToPed = false;
    let stoppedAtRed = false;

    // 1. Slow down smoothly before sharp turns
    if (nextEdge) {
      const turn = Math.abs(angleDiff(edge.heading, nextEdge.heading));
      if (turn > 0.35 && distToEdgeEnd < 115) {
        const turnSpeed = edge.isRoundabout ? 92 : Math.max(58, 128 - turn * 48);
        const blend = Math.max(0, Math.min(1, (distToEdgeEnd - 22) / 95));
        targetSpeed = Math.min(targetSpeed, turnSpeed + (baseLimit - turnSpeed) * blend);
      }
    }

    // 2. Traffic lights check
    if (!ignoreRedForEmergency) {
      const light = network.getLightStateForEdge(edge);
      const stopLineDist = edge.roadWidth * 0.62 + 12;
      const distToStop = distToEdgeEnd - stopLineDist;
      const reckless = v.personality === 'aggressive' && light === 'yellow' && distToStop < 45;

      if ((light === 'red' || (light === 'yellow' && !reckless)) && distToStop < 110 && distToStop > -14) {
        if (distToStop <= 22) {
          targetSpeed = 0;
          stoppedAtRed = true;
        } else {
          const safeApproach = Math.max(0, (distToStop - 14) * 1.45);
          targetSpeed = Math.min(targetSpeed, safeApproach);
          if (safeApproach < 12) stoppedAtRed = true;
        }
      }
    }

    // 3. Blocked road ahead (accident/roadworks)
    if (nextEdge && network.isEdgeBlocked(nextEdge, simTime) && distToEdgeEnd < 78) {
      targetSpeed = Math.min(targetSpeed, Math.max(0, (distToEdgeEnd - 30) * 1.2));
      blockedByTraffic = true;
    }
    if (network.isEdgeBlocked(edge, simTime) && !ignoreRedForEmergency && !v.incidentState) {
      // Allow creeping slowly around shoulder instead of permanent deadlock
      targetSpeed = Math.min(targetSpeed, 42);
      blockedByTraffic = true;
    }

    // 4. Safe following distance behind vehicles ahead
    const fx = Math.cos(v.phys.heading);
    const fy = Math.sin(v.phys.heading);
    const desiredGap = v.length * 0.85 + 26 + v.phys.speed * 0.36;

    for (let i = 0; i < nearbyVehicles.length; i++) {
      const other = nearbyVehicles[i];
      if (other.id === v.id) continue;
      const dx = other.phys.x - v.phys.x;
      const dy = other.phys.y - v.phys.y;
      const dist = Math.hypot(dx, dy);
      if (dist > 155) continue;

      const forwardDist = dx * fx + dy * fy;
      if (forwardDist <= 4) continue;
      const lateralDist = Math.abs(-dx * fy + dy * fx);
      const laneTolerance = (v.width + other.width) * 0.62 + 8;

      if (lateralDist < laneTolerance) {
        const bumperGap = forwardDist - (v.length * 0.5 + other.length * 0.5);
        if (bumperGap < desiredGap) {
          blockedByTraffic = true;
          if (bumperGap <= 10) {
            targetSpeed = 0;
          } else {
            const safeSpeed = other.phys.speed * 0.88 + Math.max(0, (bumperGap - 14) * 1.5);
            targetSpeed = Math.min(targetSpeed, Math.max(0, safeSpeed));
          }
        }
      }
    }

    // 5. Yield to pedestrians crossing ahead
    for (let i = 0; i < pedestrians.length; i++) {
      const ped = pedestrians[i];
      if (!ped.active) continue;
      if (ped.state !== 'crossing' && ped.state !== 'running_cross' && ped.state !== 'dropped_item') continue;
      const dx = ped.x - v.phys.x;
      const dy = ped.y - v.phys.y;
      const forwardDist = dx * fx + dy * fy;
      if (forwardDist < 6 || forwardDist > 96) continue;
      const lateralDist = Math.abs(-dx * fy + dy * fx);
      if (lateralDist < v.width * 0.9 + 18) {
        yieldedToPed = true;
        if (forwardDist < 42) {
          targetSpeed = 0;
        } else {
          targetSpeed = Math.min(targetSpeed, Math.max(0, (forwardDist - 28) * 1.3));
        }
      }
    }

    return { targetSpeed, blockedByTraffic, yieldedToPed, stoppedAtRed };
  }
}
