import { NavigationSystem } from './NavigationSystem';
import { PedestrianManager } from './PedestrianManager';
import { RoadNetwork } from './RoadNetwork';
import { TrafficManager } from './TrafficManager';
import { CityEvent, CityEventKind, Vehicle } from './types';

export class EventSystem {
  public events: CityEvent[] = [];
  private nextEventId = 1;
  private spawnTimer = 14; // first interesting event happens quickly!

  public update(
    dt: number,
    simTime: number,
    network: RoadNetwork,
    traffic: TrafficManager,
    nav: NavigationSystem,
    pedMgr: PedestrianManager,
  ): { spawned?: CityEvent; sirenTriggered?: boolean } {
    let spawned: CityEvent | undefined;
    let sirenTriggered = false;

    // Update existing events & clean up expired ones
    for (let i = this.events.length - 1; i >= 0; i--) {
      const ev = this.events[i];
      ev.remaining -= dt;
      if (ev.remaining <= 0) {
        ev.active = false;
        // Release vehicles involved in incident
        for (const vid of ev.vehicleIds) {
          const v = traffic.vehicles.find((car) => car.id === vid);
          if (v && !v.isPlayerTaxi) {
            if (v.kind === 'ambulance' || v.kind === 'fire') {
              // Keep emergency vehicle alive until off-event or remove gently
              v.sirenActive = false;
            }
            v.incidentState = 'normal';
            v.blinker = 'none';
            v.phys.damage = Math.min(v.phys.damage, 15);
          }
        }
        this.events.splice(i, 1);
      }
    }

    // Periodically spawn a fresh systemic event
    this.spawnTimer -= dt;
    if (this.spawnTimer <= 0 && this.events.length < 3) {
      const kinds: CityEventKind[] = [
        'accident',
        'roadworks',
        'ambulance',
        'fire',
        'breakdown',
        'police_stop',
        'bus_crowd',
      ];
      const pick = kinds[Math.floor(Math.random() * kinds.length)];
      const ev = this.triggerEvent(pick, simTime, network, traffic, nav, pedMgr);
      if (ev) {
        spawned = ev;
        if (pick === 'ambulance' || pick === 'fire' || pick === 'police_stop') {
          sirenTriggered = true;
        }
      }
      this.spawnTimer = 26 + Math.random() * 20;
    }

    return { spawned, sirenTriggered };
  }

  public triggerEvent(
    kind: CityEventKind,
    simTime: number,
    network: RoadNetwork,
    traffic: TrafficManager,
    nav: NavigationSystem,
    pedMgr: PedestrianManager,
  ): CityEvent | null {
    const candidates = traffic.vehicles.filter(
      (v) =>
        !v.isPlayerTaxi &&
        v.incidentState === 'normal' &&
        v.kind !== 'bus' &&
        v.kind !== 'ambulance' &&
        v.kind !== 'fire' &&
        v.currentEdgeId !== null,
    );

    if (kind === 'accident' && candidates.length >= 1) {
      const car = candidates[Math.floor(Math.random() * candidates.length)];
      const edge = car.currentEdgeId ? network.edges.get(car.currentEdgeId) : null;
      if (!edge || edge.isRoundabout || edge.isBridge) return null;

      car.incidentState = 'crashed';
      car.blinker = 'hazard';
      car.phys.damage = 75;
      car.phys.vx = 0;
      car.phys.vy = 0;
      car.phys.speed = 0;
      network.blockEdge(edge.id, 34, simTime, 'accident');

      const ev: CityEvent = {
        id: `ev_${this.nextEventId++}`,
        kind: 'accident',
        title: 'ДТП на дороге',
        description: 'Полоса частично перекрыта — автопилот ищет объезд',
        x: car.phys.x,
        y: car.phys.y,
        edgeId: edge.id,
        vehicleIds: [car.id],
        startTime: simTime,
        duration: 34,
        remaining: 34,
        active: true,
        severity: 'alert',
      };
      this.events.push(ev);
      return ev;
    }

    if (kind === 'breakdown' && candidates.length >= 1) {
      const car = candidates[Math.floor(Math.random() * candidates.length)];
      const edge = car.currentEdgeId ? network.edges.get(car.currentEdgeId) : null;
      if (!edge || edge.isRoundabout) return null;

      car.incidentState = 'broken';
      car.blinker = 'hazard';
      car.phys.vx = 0;
      car.phys.vy = 0;
      car.phys.speed = 0;
      network.blockEdge(edge.id, 28, simTime, 'breakdown');

      const ev: CityEvent = {
        id: `ev_${this.nextEventId++}`,
        kind: 'breakdown',
        title: 'Поломка автомобиля',
        description: 'Машина на аварийке у обочины замедляет поток',
        x: car.phys.x,
        y: car.phys.y,
        edgeId: edge.id,
        vehicleIds: [car.id],
        startTime: simTime,
        duration: 28,
        remaining: 28,
        active: true,
        severity: 'warning',
      };
      this.events.push(ev);
      return ev;
    }

    if (kind === 'roadworks') {
      const validEdges = network.edgeList.filter(
        (e) => !e.isBridge && !e.isRoundabout && e.length > 220 && !network.isEdgeBlocked(e, simTime),
      );
      if (validEdges.length === 0) return null;
      const edge = validEdges[Math.floor(Math.random() * validEdges.length)];
      network.blockEdge(edge.id, 42, simTime, 'roadworks');
      const mx = (edge.ax + edge.bx) * 0.5;
      const my = (edge.ay + edge.by) * 0.5;
      const ev: CityEvent = {
        id: `ev_${this.nextEventId++}`,
        kind: 'roadworks',
        title: 'Дорожные работы',
        description: 'Участок огорожен — транспорт объезжает препятствие',
        x: mx,
        y: my,
        edgeId: edge.id,
        vehicleIds: [],
        startTime: simTime,
        duration: 42,
        remaining: 42,
        active: true,
        severity: 'warning',
      };
      this.events.push(ev);
      return ev;
    }

    if (kind === 'ambulance' || kind === 'fire') {
      const startNode = network.getRandomNode();
      const startEdgeId = startNode.outEdges[0];
      const destNode = network.getRandomNode((n) => n.id !== startNode.id);
      if (!startEdgeId) return null;

      // Keep emergency vehicle count reasonable (PSP budget)
      const existing = traffic.vehicles.find((v) => v.kind === kind);
      let v: Vehicle | null = null;
      if (existing) {
        existing.sirenActive = true;
        traffic.assignNewRoute(existing, network, nav, simTime, destNode.id);
        v = existing;
      } else {
        v = traffic.spawnVehicle(kind, network, nav, simTime, startEdgeId, destNode.id);
      }
      if (!v) return null;

      const ev: CityEvent = {
        id: `ev_${this.nextEventId++}`,
        kind,
        title: kind === 'ambulance' ? 'Скорая помощь' : 'Пожарная бригада',
        description: 'Спецтранспорт движется с включённой сиреной',
        x: v.phys.x,
        y: v.phys.y,
        vehicleIds: [v.id],
        startTime: simTime,
        duration: 28,
        remaining: 28,
        active: true,
        severity: 'info',
      };
      this.events.push(ev);
      return ev;
    }

    if (kind === 'police_stop' && candidates.length >= 1) {
      const car = candidates[Math.floor(Math.random() * candidates.length)];
      const edge = car.currentEdgeId ? network.edges.get(car.currentEdgeId) : null;
      if (!edge || edge.isBridge || edge.isRoundabout) return null;
      car.incidentState = 'pulled_over';
      car.blinker = 'right';
      car.phys.vx = 0;
      car.phys.vy = 0;
      car.phys.speed = 0;
      network.blockEdge(edge.id, 24, simTime, 'police');

      const ev: CityEvent = {
        id: `ev_${this.nextEventId++}`,
        kind: 'police_stop',
        title: 'Проверка полицией',
        description: 'Патруль остановил нарушителя на обочине',
        x: car.phys.x,
        y: car.phys.y,
        edgeId: edge.id,
        vehicleIds: [car.id],
        startTime: simTime,
        duration: 24,
        remaining: 24,
        active: true,
        severity: 'info',
      };
      this.events.push(ev);
      return ev;
    }

    if (kind === 'bus_crowd') {
      const bus = traffic.vehicles.find((v) => v.kind === 'bus');
      if (!bus) return null;
      bus.atBusStopTimer = 4.5;
      pedMgr.triggerBusExitCrowd(bus.phys.x + 18, bus.phys.y + 18, 4);
      const ev: CityEvent = {
        id: `ev_${this.nextEventId++}`,
        kind: 'bus_crowd',
        title: 'Автобус на остановке',
        description: 'Группа пассажиров выходит на тротуар',
        x: bus.phys.x,
        y: bus.phys.y,
        vehicleIds: [bus.id],
        startTime: simTime,
        duration: 8,
        remaining: 8,
        active: true,
        severity: 'info',
      };
      this.events.push(ev);
      return ev;
    }

    return null;
  }

  public getLatestFocusEvent(): CityEvent | null {
    if (this.events.length === 0) return null;
    const alertEv = this.events.find((e) => e.severity === 'alert');
    return alertEv ?? this.events[this.events.length - 1];
  }
}
