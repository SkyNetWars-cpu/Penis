import { NavigationSystem } from './NavigationSystem';
import { RoadNetwork } from './RoadNetwork';
import { DriverPersonality, Vehicle, VehicleKind } from './types';

const SEDAN_COLORS = [
  '#c84b31',
  '#355c7d',
  '#d8d8d2',
  '#3a4750',
  '#6c7a58',
  '#9c6644',
  '#2c3e50',
  '#b5838d',
  '#4a6fa5',
  '#7f8c8d',
];

const PERSONALITIES: DriverPersonality[] = [
  'cautious',
  'aggressive',
  'slow',
  'nervous',
  'weaver',
  'lawful',
];

export class TrafficManager {
  public vehicles: Vehicle[] = [];
  private nextId = 1;

  public createPlayerTaxi(network: RoadNetwork, nav: NavigationSystem, simTime: number): Vehicle {
    const startEdge = network.edges.get('n_3_3->n_3_2') ?? network.edgeList[0];
    const startX = (startEdge.ax + startEdge.bx) * 0.5;
    const startY = (startEdge.ay + startEdge.by) * 0.5;

    const taxi: Vehicle = {
      id: 'player_taxi',
      kind: 'player_taxi',
      personality: 'lawful',
      length: 44,
      width: 22,
      mass: 1450,
      maxSpeed: 210,
      accelPower: 185,
      brakePower: 295,
      color: '#f5b31a', // Iconic warm amber-yellow cab
      secondaryColor: '#1f2937',
      phys: {
        x: startX,
        y: startY,
        vx: 0,
        vy: 0,
        speed: 0,
        accel: 0,
        heading: startEdge.heading,
        angularVel: 0,
        steerAngle: 0,
        gear: 1,
        rpm: 0.16,
        throttle: 0,
        brake: 0,
        pitch: 0,
        roll: 0,
        vib: 0,
        damage: 4,
        tireWear: 6,
        fuel: 88,
      },
      currentEdgeId: startEdge.id,
      routeEdgeIds: [startEdge.id],
      routeIndex: 0,
      laneOffset: 0,
      targetLaneOffset: 0,
      desiredSpeedFactor: 1.0,
      blinker: 'none',
      blinkerTimer: 0,
      headlightsOn: true,
      braking: false,
      reversing: false,
      doorOpenLeft: 0,
      doorOpenRight: 0,
      sirenActive: false,
      sirenPhase: 0,
      stopTimer: 0,
      stuckTimer: 0,
      honkCooldown: 0,
      rerouteCooldown: 0,
      atBusStopTimer: 0,
      incidentState: 'normal',
      incidentTimer: 0,
      smokeTimer: 0,
      lodZone: 0,
      isPlayerTaxi: true,
      passengerCount: 0,
    };

    const dest = network.getRandomNode((n) => n.id !== startEdge.to);
    const route = nav.findRoute(network, startEdge.to, dest.id, simTime);
    taxi.routeEdgeIds = [startEdge.id, ...route];
    this.vehicles.push(taxi);
    return taxi;
  }

  public spawnInitialTraffic(network: RoadNetwork, nav: NavigationSystem, simTime: number, count = 34): void {
    const kinds: VehicleKind[] = [
      'sedan',
      'sedan',
      'sedan',
      'sedan',
      'sedan',
      'van',
      'van',
      'taxi',
      'taxi',
      'truck',
      'truck',
      'bus',
      'bus',
      'motorcycle',
      'motorcycle',
      'police',
    ];
    for (let i = 0; i < count; i++) {
      const kind = kinds[i % kinds.length];
      this.spawnVehicle(kind, network, nav, simTime);
    }
  }

  public spawnVehicle(
    kind: VehicleKind,
    network: RoadNetwork,
    nav: NavigationSystem,
    simTime: number,
    forcedEdgeId?: string,
    forcedDestNodeId?: string,
  ): Vehicle | null {
    const edge =
      (forcedEdgeId ? network.edges.get(forcedEdgeId) : undefined) ??
      network.edgeList[Math.floor(Math.random() * network.edgeList.length)];
    if (!edge) return null;

    const t = 0.2 + Math.random() * 0.6;
    const x = edge.ax + (edge.bx - edge.ax) * t;
    const y = edge.ay + (edge.by - edge.ay) * t;

    // Avoid spawning right on top of another car
    for (let i = 0; i < this.vehicles.length; i++) {
      const other = this.vehicles[i];
      if (Math.hypot(other.phys.x - x, other.phys.y - y) < 68) {
        if (!forcedEdgeId) return null;
      }
    }

    const personality = PERSONALITIES[Math.floor(Math.random() * PERSONALITIES.length)];
    let length = 42;
    let width = 20;
    let mass = 1350;
    let maxSpeed = 165;
    let accelPower = 150;
    let brakePower = 240;
    let color = SEDAN_COLORS[Math.floor(Math.random() * SEDAN_COLORS.length)];
    let secondaryColor = '#1e293b';

    switch (kind) {
      case 'taxi':
        color = '#e6a825';
        secondaryColor = '#1f2937';
        break;
      case 'bus':
        length = 74;
        width = 25;
        mass = 8200;
        maxSpeed = 128;
        accelPower = 92;
        brakePower = 180;
        color = '#2c6e9b';
        secondaryColor = '#f1f5f9';
        break;
      case 'truck':
        length = 68;
        width = 26;
        mass = 9500;
        maxSpeed = 132;
        accelPower = 88;
        brakePower = 175;
        color = Math.random() > 0.5 ? '#c4cdd4' : '#94a3b8';
        secondaryColor = '#3b4a59';
        break;
      case 'van':
        length = 48;
        width = 22;
        mass = 2400;
        maxSpeed = 150;
        accelPower = 128;
        brakePower = 215;
        color = Math.random() > 0.5 ? '#e2e8f0' : '#475569';
        break;
      case 'motorcycle':
        length = 26;
        width = 11;
        mass = 240;
        maxSpeed = 195;
        accelPower = 215;
        brakePower = 260;
        color = Math.random() > 0.5 ? '#dc2626' : '#0f172a';
        secondaryColor = '#f8fafc';
        break;
      case 'police':
        length = 44;
        width = 21;
        mass = 1650;
        maxSpeed = 205;
        accelPower = 195;
        brakePower = 290;
        color = '#f8fafc';
        secondaryColor = '#1e3a8a';
        break;
      case 'ambulance':
        length = 52;
        width = 23;
        mass = 3100;
        maxSpeed = 198;
        accelPower = 168;
        brakePower = 250;
        color = '#f8fafc';
        secondaryColor = '#dc2626';
        break;
      case 'fire':
        length = 66;
        width = 26;
        mass = 9200;
        maxSpeed = 178;
        accelPower = 135;
        brakePower = 215;
        color = '#dc2626';
        secondaryColor = '#f8fafc';
        break;
      default:
        break;
    }

    const desiredSpeedFactor =
      personality === 'slow'
        ? 0.72
        : personality === 'cautious'
          ? 0.84
          : personality === 'aggressive'
            ? 1.15
            : personality === 'nervous'
              ? 0.9
              : 0.98;

    const v: Vehicle = {
      id: `v_${this.nextId++}`,
      kind,
      personality,
      length,
      width,
      mass,
      maxSpeed,
      accelPower,
      brakePower,
      color,
      secondaryColor,
      phys: {
        x,
        y,
        vx: Math.cos(edge.heading) * 60,
        vy: Math.sin(edge.heading) * 60,
        speed: 60,
        accel: 0,
        heading: edge.heading,
        angularVel: 0,
        steerAngle: 0,
        gear: 2,
        rpm: 0.35,
        throttle: 0.2,
        brake: 0,
        pitch: 0,
        roll: 0,
        vib: 0,
        damage: 0,
        tireWear: 0,
        fuel: 100,
      },
      currentEdgeId: edge.id,
      routeEdgeIds: [edge.id],
      routeIndex: 0,
      laneOffset: 0,
      targetLaneOffset: 0,
      desiredSpeedFactor,
      blinker: 'none',
      blinkerTimer: 0,
      headlightsOn: true,
      braking: false,
      reversing: false,
      doorOpenLeft: 0,
      doorOpenRight: 0,
      sirenActive: kind === 'ambulance' || kind === 'fire',
      sirenPhase: Math.random() * Math.PI * 2,
      stopTimer: 0,
      stuckTimer: 0,
      honkCooldown: 0,
      rerouteCooldown: 0,
      atBusStopTimer: 0,
      incidentState: 'normal',
      incidentTimer: 0,
      smokeTimer: 0,
      lodZone: 1,
      passengerCount: 0,
    };

    this.assignNewRoute(v, network, nav, simTime, forcedDestNodeId);
    this.vehicles.push(v);
    return v;
  }

  public assignNewRoute(
    v: Vehicle,
    network: RoadNetwork,
    nav: NavigationSystem,
    simTime: number,
    forcedDestNodeId?: string,
  ): void {
    const edge = v.currentEdgeId ? network.edges.get(v.currentEdgeId) : null;
    if (!edge) return;

    const destId =
      forcedDestNodeId ??
      network.getRandomNode((n) => {
        if (n.id === edge.to) return false;
        if (v.kind === 'truck' && n.district === 'oldtown') return false;
        return true;
      }).id;

    const route = nav.findRoute(network, edge.to, destId, simTime, {
      avoidBlocked: v.kind !== 'ambulance' && v.kind !== 'fire',
      smartReroute: true,
    });
    v.routeEdgeIds = [edge.id, ...route];
    v.routeIndex = 0;
  }
}
