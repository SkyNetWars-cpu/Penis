import { Pedestrian, Vehicle } from './types';

// PSP-inspired spatial grid partitioning & distance LOD manager
export class PerformanceManager {
  public readonly cellSize = 260;
  private vehicleCells: Map<number, Vehicle[]> = new Map();
  private scratchVehicles: Vehicle[] = [];
  public fps = 60;
  private frameAccum = 0;
  private frameCount = 0;

  private key(cx: number, cy: number): number {
    return (cx + 100) * 1000 + (cy + 100);
  }

  public recordFrame(dtReal: number): void {
    this.frameAccum += dtReal;
    this.frameCount++;
    if (this.frameAccum >= 0.4) {
      this.fps = Math.round(this.frameCount / this.frameAccum);
      this.frameAccum = 0;
      this.frameCount = 0;
    }
  }

  public rebuildVehicleGrid(vehicles: Vehicle[]): void {
    for (const list of this.vehicleCells.values()) {
      list.length = 0;
    }
    for (let i = 0; i < vehicles.length; i++) {
      const v = vehicles[i];
      const cx = Math.floor(v.phys.x / this.cellSize);
      const cy = Math.floor(v.phys.y / this.cellSize);
      const k = this.key(cx, cy);
      let bucket = this.vehicleCells.get(k);
      if (!bucket) {
        bucket = [];
        this.vehicleCells.set(k, bucket);
      }
      bucket.push(v);
    }
  }

  public getNearbyVehicles(x: number, y: number): Vehicle[] {
    this.scratchVehicles.length = 0;
    const cx = Math.floor(x / this.cellSize);
    const cy = Math.floor(y / this.cellSize);
    for (let ox = -1; ox <= 1; ox++) {
      for (let oy = -1; oy <= 1; oy++) {
        const bucket = this.vehicleCells.get(this.key(cx + ox, cy + oy));
        if (!bucket) continue;
        for (let i = 0; i < bucket.length; i++) {
          this.scratchVehicles.push(bucket[i]);
        }
      }
    }
    return this.scratchVehicles;
  }

  public updateLOD(vehicles: Vehicle[], pedestrians: Pedestrian[], camX: number, camY: number): void {
    // 4-tier simulation zones inspired by PSP memory & CPU budgeting:
    // Zone 0 (Near < 640px): full physics, full AI, shadows, lights, audio
    // Zone 1 (Mid < 1250px): simplified steering, lights
    // Zone 2 (Far < 1900px): lightweight travel
    // Zone 3 (Very far): culled from expensive checks
    for (let i = 0; i < vehicles.length; i++) {
      const v = vehicles[i];
      if (v.isPlayerTaxi) {
        v.lodZone = 0;
        continue;
      }
      const d = Math.hypot(v.phys.x - camX, v.phys.y - camY);
      if (d < 640) v.lodZone = 0;
      else if (d < 1250) v.lodZone = 1;
      else if (d < 1900) v.lodZone = 2;
      else v.lodZone = 3;
    }

    for (let i = 0; i < pedestrians.length; i++) {
      const p = pedestrians[i];
      if (!p.active) continue;
      const d = Math.hypot(p.x - camX, p.y - camY);
      if (d < 580) p.lodZone = 0;
      else if (d < 1100) p.lodZone = 1;
      else if (d < 1700) p.lodZone = 2;
      else p.lodZone = 3;
    }
  }
}
