import { RoadNetwork } from './RoadNetwork';
import { CityData } from './CityGenerator';
import { Pedestrian, Vehicle } from './types';

const SHIRT_COLORS = [
  '#e2e8f0',
  '#b91c1c',
  '#1d4ed8',
  '#ca8a04',
  '#0f766e',
  '#6d28d9',
  '#c2410c',
  '#475569',
  '#be123c',
  '#15803d',
];
const PANTS_COLORS = ['#1e293b', '#334155', '#3f3f46', '#1f2937', '#44403c'];
const HAIR_COLORS = ['#1c1917', '#451a03', '#78350f', '#a16207', '#71717a'];
const UMBRELLA_COLORS = ['#dc2626', '#2563eb', '#0d9488', '#ca8a04', '#4f46e5', '#f1f5f9', '#1f2937'];

export class PedestrianManager {
  public pedestrians: Pedestrian[] = [];
  private maxPool = 110;
  private nextId = 1;

  public spawnInitial(city: CityData): void {
    this.pedestrians = [];
    for (let i = 0; i < this.maxPool; i++) {
      const p = this.createOne(city);
      p.active = i < 82;
      this.pedestrians.push(p);
    }
  }

  private createOne(city: CityData): Pedestrian {
    const sw = city.sidewalkPolys[Math.floor(Math.random() * city.sidewalkPolys.length)];
    const side = Math.floor(Math.random() * 4);
    let x = sw.x + 12;
    let y = sw.y + 12;
    let tx = sw.x + sw.w - 12;
    let ty = sw.y + 12;

    if (side === 0) {
      x = sw.x + 10 + Math.random() * (sw.w - 20);
      y = sw.y + 10;
      tx = sw.x + (Math.random() > 0.5 ? 12 : sw.w - 12);
      ty = y;
    } else if (side === 1) {
      x = sw.x + sw.w - 10;
      y = sw.y + 10 + Math.random() * (sw.h - 20);
      tx = x;
      ty = sw.y + (Math.random() > 0.5 ? 12 : sw.h - 12);
    } else if (side === 2) {
      x = sw.x + 10 + Math.random() * (sw.w - 20);
      y = sw.y + sw.h - 10;
      tx = sw.x + (Math.random() > 0.5 ? 12 : sw.w - 12);
      ty = y;
    } else {
      x = sw.x + 10;
      y = sw.y + 10 + Math.random() * (sw.h - 20);
      tx = x;
      ty = sw.y + (Math.random() > 0.5 ? 12 : sw.h - 12);
    }

    return {
      id: `ped_${this.nextId++}`,
      x,
      y,
      vx: 0,
      vy: 0,
      heading: Math.atan2(ty - y, tx - x),
      speed: 22 + Math.random() * 16,
      state: Math.random() < 0.16 ? 'standing_cafe' : 'walking',
      targetX: tx,
      targetY: ty,
      waitTimer: Math.random() * 5,
      walkCycle: Math.random() * Math.PI * 2,
      shirtColor: SHIRT_COLORS[Math.floor(Math.random() * SHIRT_COLORS.length)],
      pantsColor: PANTS_COLORS[Math.floor(Math.random() * PANTS_COLORS.length)],
      hairColor: HAIR_COLORS[Math.floor(Math.random() * HAIR_COLORS.length)],
      umbrellaColor: null,
      hasBag: Math.random() < 0.3,
      crosswalkIndex: -1,
      active: true,
      lodZone: 1,
    };
  }

  public spawnPassengerPed(x: number, y: number, targetX: number, targetY: number, shirtColor: string, hairColor: string): Pedestrian {
    const reuse = this.pedestrians.find((p) => !p.active);
    if (reuse) {
      reuse.active = true;
      reuse.x = x;
      reuse.y = y;
      reuse.targetX = targetX;
      reuse.targetY = targetY;
      reuse.shirtColor = shirtColor;
      reuse.hairColor = hairColor;
      reuse.state = 'hailing_taxi';
      reuse.waitTimer = 0;
      reuse.hasBag = true;
      reuse.lodZone = 0;
      return reuse;
    }
    const p: Pedestrian = {
      id: `ped_pass_${this.nextId++}`,
      x,
      y,
      vx: 0,
      vy: 0,
      heading: Math.atan2(targetY - y, targetX - x),
      speed: 36,
      state: 'hailing_taxi',
      targetX,
      targetY,
      waitTimer: 0,
      walkCycle: 0,
      shirtColor,
      pantsColor: '#1e293b',
      hairColor,
      umbrellaColor: null,
      hasBag: true,
      crosswalkIndex: -1,
      active: true,
      lodZone: 0,
    };
    this.pedestrians.push(p);
    return p;
  }

  public update(
    dt: number,
    network: RoadNetwork,
    city: CityData,
    vehicles: Vehicle[],
    isRaining: boolean,
    pedMult: number,
  ): { droppedItemPos?: { x: number; y: number } } {
    let droppedItemPos: { x: number; y: number } | undefined;
    const activeTarget = Math.max(24, Math.min(this.maxPool - 6, Math.round(88 * pedMult)));
    let currentActive = 0;

    for (let i = 0; i < this.pedestrians.length; i++) {
      const p = this.pedestrians[i];
      if (!p.active) continue;
      if (p.state === 'hailing_taxi' || p.state === 'boarding_taxi' || p.state === 'alighting_taxi') {
        currentActive++;
        continue;
      }
      currentActive++;

      // Umbrella during rain
      if (isRaining && !p.umbrellaColor) {
        p.umbrellaColor = UMBRELLA_COLORS[i % UMBRELLA_COLORS.length];
      } else if (!isRaining && p.umbrellaColor && Math.random() < dt * 0.25) {
        p.umbrellaColor = null;
      }

      if (p.lodZone === 3) continue;

      if (p.state === 'standing_cafe' || p.state === 'waiting_bus') {
        p.waitTimer -= dt;
        if (p.waitTimer <= 0) {
          p.state = 'walking';
          this.pickNextSidewalkTarget(p, city);
        }
        continue;
      }

      if (p.state === 'dropped_item') {
        p.droppedItemTimer = (p.droppedItemTimer ?? 0) - dt;
        if (p.droppedItemTimer <= 0) {
          p.state = 'crossing';
        }
        continue;
      }

      if (p.state === 'waiting_cross') {
        const cw = network.crosswalks[p.crosswalkIndex];
        if (!cw || network.isCrosswalkGreenForPed(cw)) {
          p.state = Math.random() < 0.14 ? 'running_cross' : 'crossing';
        }
        continue;
      }

      const dx = p.targetX - p.x;
      const dy = p.targetY - p.y;
      const dist = Math.hypot(dx, dy);

      if (dist < 6) {
        if (p.state === 'crossing' || p.state === 'running_cross') {
          p.state = 'walking';
          this.pickNextSidewalkTarget(p, city);
        } else {
          const roll = Math.random();
          if (roll < 0.16) {
            p.state = 'standing_cafe';
            p.waitTimer = 3.5 + Math.random() * 5.5;
          } else if (roll < 0.34 && network.crosswalks.length > 0) {
            // Try nearest crosswalk
            let bestIdx = -1;
            let bestDist = 140;
            for (let c = 0; c < network.crosswalks.length; c++) {
              const cw = network.crosswalks[c];
              const d = Math.hypot(cw.x1 - p.x, cw.y1 - p.y);
              if (d < bestDist) {
                bestDist = d;
                bestIdx = c;
              }
            }
            if (bestIdx >= 0) {
              const cw = network.crosswalks[bestIdx];
              p.crosswalkIndex = bestIdx;
              p.targetX = cw.x2;
              p.targetY = cw.y2;
              p.state = network.isCrosswalkGreenForPed(cw) ? 'crossing' : 'waiting_cross';
            } else {
              this.pickNextSidewalkTarget(p, city);
            }
          } else {
            this.pickNextSidewalkTarget(p, city);
          }
        }
        continue;
      }

      const moveSpeed = p.state === 'running_cross' ? p.speed * 1.95 : p.state === 'fleeing' ? p.speed * 2.1 : p.speed;
      p.vx = (dx / dist) * moveSpeed;
      p.vy = (dy / dist) * moveSpeed;
      p.heading = Math.atan2(p.vy, p.vx);

      // Dodge oncoming vehicles slightly when crossing
      if ((p.state === 'crossing' || p.state === 'running_cross') && p.lodZone === 0) {
        for (let vi = 0; vi < vehicles.length; vi++) {
          const v = vehicles[vi];
          if (v.phys.speed < 25) continue;
          const vd = Math.hypot(v.phys.x - p.x, v.phys.y - p.y);
          if (vd < 52) {
            // Hurry across!
            p.vx *= 1.45;
            p.vy *= 1.45;
            if (Math.random() < dt * 0.08 && !droppedItemPos) {
              p.state = 'dropped_item';
              p.droppedItemTimer = 1.6;
              droppedItemPos = { x: p.x, y: p.y };
            }
            break;
          }
        }
      }

      p.x += p.vx * dt;
      p.y += p.vy * dt;
      p.walkCycle += dt * (moveSpeed * 0.28);
    }

    // Balance active population gently by time of day
    if (currentActive < activeTarget && Math.random() < dt * 2) {
      const inactive = this.pedestrians.find((p) => !p.active);
      if (inactive) inactive.active = true;
    }

    return { droppedItemPos };
  }

  public triggerBusExitCrowd(x: number, y: number, count = 3): void {
    let spawned = 0;
    for (const p of this.pedestrians) {
      if (!p.active && spawned < count) {
        p.active = true;
        p.x = x + (Math.random() - 0.5) * 18;
        p.y = y + (Math.random() - 0.5) * 18;
        p.targetX = p.x + (Math.random() - 0.5) * 80;
        p.targetY = p.y + (Math.random() - 0.5) * 80;
        p.state = 'walking';
        p.lodZone = 0;
        spawned++;
      }
    }
  }

  private pickNextSidewalkTarget(p: Pedestrian, city: CityData): void {
    // Find current sidewalk block
    let best = city.sidewalkPolys[0];
    let bestDist = Infinity;
    for (const sw of city.sidewalkPolys) {
      const cx = sw.x + sw.w / 2;
      const cy = sw.y + sw.h / 2;
      const d = Math.hypot(cx - p.x, cy - p.y);
      if (d < bestDist) {
        bestDist = d;
        best = sw;
      }
    }
    const edge = Math.floor(Math.random() * 4);
    const pad = 10;
    if (edge === 0) {
      p.targetX = best.x + pad + Math.random() * (best.w - pad * 2);
      p.targetY = best.y + pad;
    } else if (edge === 1) {
      p.targetX = best.x + best.w - pad;
      p.targetY = best.y + pad + Math.random() * (best.h - pad * 2);
    } else if (edge === 2) {
      p.targetX = best.x + pad + Math.random() * (best.w - pad * 2);
      p.targetY = best.y + best.h - pad;
    } else {
      p.targetX = best.x + pad;
      p.targetY = best.y + pad + Math.random() * (best.h - pad * 2);
    }
  }

  public getActiveCount(): number {
    let c = 0;
    for (let i = 0; i < this.pedestrians.length; i++) {
      if (this.pedestrians[i].active) c++;
    }
    return c;
  }
}
