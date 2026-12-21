import { NavigationSystem } from './NavigationSystem';
import { PassengerSystem } from './PassengerSystem';
import { PedestrianManager } from './PedestrianManager';
import { RoadNetwork } from './RoadNetwork';
import {
  PassengerOrder,
  PointOfInterest,
  TaxiMissionState,
  TimePhase,
  UpgradeState,
  Vehicle,
} from './types';

export interface DispatchEvent {
  type:
    | 'new_order'
    | 'arrived_pickup'
    | 'boarding_done'
    | 'trip_complete'
    | 'order_cancelled'
    | 'rerouted'
    | 'heading_gas'
    | 'refueled'
    | 'heading_service'
    | 'serviced'
    | 'door_open'
    | 'door_close';
  order?: PassengerOrder;
  payout?: number;
  tip?: number;
  message?: string;
}

export class TaxiDispatch {
  public state: TaxiMissionState = 'idle';
  public activeOrder: PassengerOrder | null = null;
  public pullOverTarget: { x: number; y: number } | null = null;
  public waitTimer = 0;
  public speedPrefMultiplier = 1.0;
  public forceStop = false;
  private passengerSys = new PassengerSystem();
  private gasPOI: PointOfInterest | null = null;
  private servicePOI: PointOfInterest | null = null;
  private boardingPedId: string | null = null;

  public update(
    dt: number,
    taxi: Vehicle,
    pois: PointOfInterest[],
    network: RoadNetwork,
    nav: NavigationSystem,
    pedMgr: PedestrianManager,
    timePhase: TimePhase,
    simTime: number,
    upgrades: UpgradeState,
    hardBrakingNow: boolean,
  ): DispatchEvent[] {
    const events: DispatchEvent[] = [];
    this.forceStop = false;

    // Smooth door animation decay
    const wantDoorOpen = this.state === 'boarding' || this.state === 'alighting';
    const doorGoal = wantDoorOpen ? 1 : 0;
    taxi.doorOpenRight += (doorGoal - taxi.doorOpenRight) * Math.min(1, dt * 5.2);

    if (this.activeOrder && this.activeOrder.complaintTimer > 0) {
      this.activeOrder.complaintTimer = Math.max(0, this.activeOrder.complaintTimer - dt);
    }

    // Nervous/cautious passenger reacts to hard braking!
    if (
      hardBrakingNow &&
      this.state === 'heading_to_dropoff' &&
      this.activeOrder &&
      this.activeOrder.complaintTimer <= 0
    ) {
      this.activeOrder.satisfaction = Math.max(30, this.activeOrder.satisfaction - 9);
      if (this.activeOrder.type === 'nervous' || this.activeOrder.type === 'family') {
        this.activeOrder.complaintText = '«Пожалуйста, аккуратнее тормозите!»';
        this.activeOrder.complaintTimer = 4.5;
      }
    }

    // State machine
    switch (this.state) {
      case 'idle': {
        this.pullOverTarget = null;
        this.speedPrefMultiplier = 1.0;
        // Check maintenance first if needed!
        if (taxi.phys.fuel < 22) {
          const gasList = pois.filter((p) => p.kind === 'gas_station');
          if (gasList.length > 0) {
            this.gasPOI = this.findNearestPOI(taxi, gasList);
            this.routeTaxiTo(taxi, this.gasPOI, network, nav, simTime, upgrades.navigation);
            this.state = 'heading_to_gas';
            events.push({ type: 'heading_gas', message: `Мало топлива · едет на ${this.gasPOI.name}` });
            break;
          }
        }
        if (taxi.phys.damage > 55 || taxi.phys.tireWear > 70) {
          const svcList = pois.filter((p) => p.kind === 'service_station');
          if (svcList.length > 0) {
            this.servicePOI = this.findNearestPOI(taxi, svcList);
            this.routeTaxiTo(taxi, this.servicePOI, network, nav, simTime, upgrades.navigation);
            this.state = 'heading_to_service';
            events.push({ type: 'heading_service', message: `Техобслуживание · едет в ${this.servicePOI.name}` });
            break;
          }
        }

        // Dispatch new passenger order!
        this.waitTimer -= dt;
        if (this.waitTimer <= 0) {
          const ord = this.passengerSys.generateOrder(
            pois,
            timePhase,
            simTime,
            upgrades.comfort,
            upgrades.capacity,
          );
          this.activeOrder = ord;
          this.routeTaxiTo(taxi, ord.pickupPOI, network, nav, simTime, upgrades.navigation);
          this.pullOverTarget = { x: ord.pickupPOI.curbX, y: ord.pickupPOI.curbY };

          // Spawn visible waiting passenger on the sidewalk!
          const ped = pedMgr.spawnPassengerPed(
            ord.pickupPOI.x,
            ord.pickupPOI.y,
            ord.pickupPOI.x,
            ord.pickupPOI.y,
            ord.shirtColor,
            ord.hairColor,
          );
          ord.pedId = ped.id;
          this.boardingPedId = ped.id;
          this.state = 'heading_to_pickup';
          events.push({ type: 'new_order', order: ord });
        }
        break;
      }

      case 'heading_to_pickup': {
        if (!this.activeOrder) {
          this.state = 'idle';
          break;
        }
        this.activeOrder.waitElapsed += dt;
        this.activeOrder.patience = Math.max(0, this.activeOrder.patience - dt * 0.42);
        this.speedPrefMultiplier = 1.04;

        // Occasional impatience cancellation
        if (this.activeOrder.patience <= 0 && Math.random() < 0.65) {
          const cancelled = this.activeOrder;
          this.releasePed(pedMgr);
          this.activeOrder = null;
          this.pullOverTarget = null;
          this.waitTimer = 2.0;
          this.state = 'idle';
          events.push({ type: 'order_cancelled', order: cancelled });
          break;
        }

        const target = this.activeOrder.pickupPOI;
        const dist = Math.hypot(target.curbX - taxi.phys.x, target.curbY - taxi.phys.y);
        const reachedEnd = taxi.routeIndex >= taxi.routeEdgeIds.length - 1 && dist < 130;
        if (dist < 48 || reachedEnd) {
          this.state = 'waiting_for_passenger';
          this.waitTimer = 0.8;
          this.forceStop = true;
          taxi.blinker = 'right';
          events.push({ type: 'arrived_pickup', order: this.activeOrder });
        }
        break;
      }

      case 'waiting_for_passenger': {
        this.forceStop = true;
        taxi.blinker = 'hazard';
        this.waitTimer -= dt;
        if (this.waitTimer <= 0) {
          this.state = 'boarding';
          this.waitTimer = 3.2;
          events.push({ type: 'door_open' });
          // Move passenger from sidewalk toward the taxi door (no teleport!)
          const ped = pedMgr.pedestrians.find((p) => p.id === this.boardingPedId);
          if (ped) {
            ped.state = 'boarding_taxi';
            ped.targetX = taxi.phys.x - Math.sin(taxi.phys.heading) * 14;
            ped.targetY = taxi.phys.y + Math.cos(taxi.phys.heading) * 14;
          }
        }
        break;
      }

      case 'boarding': {
        this.forceStop = true;
        taxi.blinker = 'hazard';
        const ped = pedMgr.pedestrians.find((p) => p.id === this.boardingPedId);
        if (ped) {
          const dx = ped.targetX - ped.x;
          const dy = ped.targetY - ped.y;
          const d = Math.hypot(dx, dy);
          if (d > 4) {
            const step = Math.min(d, 44 * dt);
            ped.x += (dx / d) * step;
            ped.y += (dy / d) * step;
            ped.heading = Math.atan2(dy, dx);
            ped.walkCycle += dt * 11;
          } else {
            ped.active = false; // Safely entered the open cab door!
          }
        }
        this.waitTimer -= dt;
        if (this.waitTimer <= 0 && this.activeOrder) {
          taxi.passengerCount = this.activeOrder.count;
          this.routeTaxiTo(taxi, this.activeOrder.dropoffPOI, network, nav, simTime, upgrades.navigation);
          this.pullOverTarget = {
            x: this.activeOrder.dropoffPOI.curbX,
            y: this.activeOrder.dropoffPOI.curbY,
          };
          this.state = 'heading_to_dropoff';
          taxi.blinker = 'none';
          events.push({ type: 'door_close' });
          events.push({ type: 'boarding_done', order: this.activeOrder });
        }
        break;
      }

      case 'heading_to_dropoff': {
        if (!this.activeOrder) {
          this.state = 'idle';
          break;
        }
        this.speedPrefMultiplier =
          this.activeOrder.speedPref === 'fast'
            ? 1.18
            : this.activeOrder.speedPref === 'safe'
              ? 0.88
              : 1.0;

        const target = this.activeOrder.dropoffPOI;
        const dist = Math.hypot(target.curbX - taxi.phys.x, target.curbY - taxi.phys.y);
        const reachedEnd = taxi.routeIndex >= taxi.routeEdgeIds.length - 1 && dist < 130;
        if (dist < 48 || reachedEnd) {
          this.state = 'alighting';
          this.waitTimer = 2.8;
          this.forceStop = true;
          taxi.blinker = 'hazard';
          events.push({ type: 'door_open' });
          // Spawn passenger exiting door & walking onto sidewalk
          const sideX = taxi.phys.x - Math.sin(taxi.phys.heading) * 14;
          const sideY = taxi.phys.y + Math.cos(taxi.phys.heading) * 14;
          const ped = pedMgr.spawnPassengerPed(
            sideX,
            sideY,
            target.x,
            target.y,
            this.activeOrder.shirtColor,
            this.activeOrder.hairColor,
          );
          ped.state = 'alighting_taxi';
          this.boardingPedId = ped.id;
        }
        break;
      }

      case 'alighting': {
        this.forceStop = true;
        taxi.blinker = 'hazard';
        const ped = pedMgr.pedestrians.find((p) => p.id === this.boardingPedId);
        if (ped) {
          const dx = ped.targetX - ped.x;
          const dy = ped.targetY - ped.y;
          const d = Math.hypot(dx, dy);
          if (d > 4) {
            const step = Math.min(d, 40 * dt);
            ped.x += (dx / d) * step;
            ped.y += (dy / d) * step;
            ped.heading = Math.atan2(dy, dx);
            ped.walkCycle += dt * 10;
          } else {
            ped.state = 'walking';
          }
        }
        this.waitTimer -= dt;
        if (this.waitTimer <= 0 && this.activeOrder) {
          const ord = this.activeOrder;
          const tipFactor = Math.max(0, (ord.satisfaction - 50) / 50);
          const tip = Math.round(ord.tipBonus * tipFactor);
          const payout = ord.fareBase;
          taxi.passengerCount = 0;
          taxi.blinker = 'none';
          this.activeOrder = null;
          this.pullOverTarget = null;
          this.waitTimer = 2.6;
          this.state = 'idle';
          events.push({ type: 'door_close' });
          events.push({ type: 'trip_complete', order: ord, payout, tip });
        }
        break;
      }

      case 'heading_to_gas': {
        if (!this.gasPOI) {
          this.state = 'idle';
          break;
        }
        const d = Math.hypot(this.gasPOI.curbX - taxi.phys.x, this.gasPOI.curbY - taxi.phys.y);
        if (d < 60 || taxi.routeIndex >= taxi.routeEdgeIds.length - 1) {
          this.state = 'refueling';
          this.waitTimer = 4.2;
          this.forceStop = true;
          taxi.blinker = 'hazard';
        }
        break;
      }

      case 'refueling': {
        this.forceStop = true;
        taxi.phys.fuel = Math.min(100, taxi.phys.fuel + dt * 24);
        this.waitTimer -= dt;
        if (this.waitTimer <= 0) {
          taxi.phys.fuel = 100;
          taxi.blinker = 'none';
          this.state = 'idle';
          this.waitTimer = 1.2;
          events.push({ type: 'refueled', message: 'Бак полон · такси возвращается на линию' });
        }
        break;
      }

      case 'heading_to_service': {
        if (!this.servicePOI) {
          this.state = 'idle';
          break;
        }
        const d = Math.hypot(this.servicePOI.curbX - taxi.phys.x, this.servicePOI.curbY - taxi.phys.y);
        if (d < 60 || taxi.routeIndex >= taxi.routeEdgeIds.length - 1) {
          this.state = 'servicing';
          this.waitTimer = 5.0;
          this.forceStop = true;
          taxi.blinker = 'hazard';
        }
        break;
      }

      case 'servicing': {
        this.forceStop = true;
        taxi.phys.damage = Math.max(0, taxi.phys.damage - dt * 20);
        taxi.phys.tireWear = Math.max(0, taxi.phys.tireWear - dt * 22);
        this.waitTimer -= dt;
        if (this.waitTimer <= 0) {
          taxi.phys.damage = 0;
          taxi.phys.tireWear = 0;
          taxi.blinker = 'none';
          this.state = 'idle';
          this.waitTimer = 1.2;
          events.push({ type: 'serviced', message: 'Обслуживание завершено · машина как новая' });
        }
        break;
      }
    }

    return events;
  }

  public getMissionLabel(): string {
    switch (this.state) {
      case 'idle':
        return 'Поиск заказа';
      case 'heading_to_pickup':
        return this.activeOrder ? `Едет к пассажиру · ${this.activeOrder.pickupPOI.name}` : 'Едет к клиенту';
      case 'waiting_for_passenger':
        return 'Ожидание посадки';
      case 'boarding':
        return 'Посадка пассажира';
      case 'heading_to_dropoff':
        return this.activeOrder ? `В пути · ${this.activeOrder.dropoffPOI.name}` : 'Везёт пассажира';
      case 'alighting':
        return 'Высадка пассажира';
      case 'heading_to_gas':
        return 'Едет на АЗС';
      case 'refueling':
        return 'Заправка топлива';
      case 'heading_to_service':
        return 'Едет в автосервис';
      case 'servicing':
        return 'Техобслуживание';
    }
  }

  private findNearestPOI(taxi: Vehicle, list: PointOfInterest[]): PointOfInterest {
    let best = list[0];
    let bestD = Infinity;
    for (const p of list) {
      const d = Math.hypot(p.curbX - taxi.phys.x, p.curbY - taxi.phys.y);
      if (d < bestD) {
        bestD = d;
        best = p;
      }
    }
    return best;
  }

  private routeTaxiTo(
    taxi: Vehicle,
    poi: PointOfInterest,
    network: RoadNetwork,
    nav: NavigationSystem,
    simTime: number,
    navLevel: number,
  ): void {
    const currEdge = taxi.currentEdgeId ? network.edges.get(taxi.currentEdgeId) : null;
    if (!currEdge) return;
    const destEdge = network.findClosestEdge(poi.curbX, poi.curbY);
    const goalNode = destEdge ? destEdge.from : poi.nodeId;
    const route = nav.findRoute(network, currEdge.to, goalNode, simTime, {
      avoidBlocked: true,
      smartReroute: navLevel >= 1,
    });
    taxi.routeEdgeIds = [currEdge.id, ...route];
    if (destEdge && taxi.routeEdgeIds[taxi.routeEdgeIds.length - 1] !== destEdge.id) {
      const lastEdge = network.edges.get(taxi.routeEdgeIds[taxi.routeEdgeIds.length - 1]);
      if (lastEdge && lastEdge.to === destEdge.from) {
        taxi.routeEdgeIds.push(destEdge.id);
      }
    }
    taxi.routeIndex = 0;
  }

  private releasePed(pedMgr: PedestrianManager): void {
    if (!this.boardingPedId) return;
    const ped = pedMgr.pedestrians.find((p) => p.id === this.boardingPedId);
    if (ped) ped.state = 'walking';
    this.boardingPedId = null;
  }
}
