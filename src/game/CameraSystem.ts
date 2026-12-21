import { DISTRICTS, WORLD_HEIGHT, WORLD_WIDTH } from './CityGenerator';
import { CameraMode, CameraState, CityEvent, Vehicle } from './types';

export const CAMERA_MODE_LABELS: Record<CameraMode, string> = {
  follow: 'Такси',
  overview: 'Обзор',
  district: 'Район',
  event: 'Событие',
  cinematic: 'Кино',
};

export class CameraSystem {
  public state: CameraState = {
    mode: 'follow',
    x: 1580,
    y: 1260,
    targetX: 1580,
    targetY: 1260,
    zoom: 1.05,
    targetZoom: 1.05,
    tilt: 0.22,
    idleSinceUserInput: 99,
    districtCycleIndex: 3, // downtown
    districtTimer: 0,
    eventFocusId: null,
    eventFocusTimer: 0,
    userDragging: false,
    shake: 0,
  };

  public setMode(mode: CameraMode): void {
    this.state.mode = mode;
    this.state.idleSinceUserInput = 99;
    if (mode === 'overview') {
      this.state.targetZoom = 0.42;
      this.state.targetX = WORLD_WIDTH * 0.5;
      this.state.targetY = WORLD_HEIGHT * 0.5;
    } else if (mode === 'follow') {
      this.state.targetZoom = 1.08;
    } else if (mode === 'district') {
      this.state.districtCycleIndex = (this.state.districtCycleIndex + 1) % DISTRICTS.length;
      this.state.districtTimer = 0;
      this.state.targetZoom = 0.8;
    } else if (mode === 'cinematic') {
      this.state.targetZoom = 0.92;
    }
  }

  public panBy(dxWorld: number, dyWorld: number): void {
    this.state.targetX = Math.max(220, Math.min(WORLD_WIDTH - 220, this.state.targetX + dxWorld));
    this.state.targetY = Math.max(200, Math.min(WORLD_HEIGHT - 200, this.state.targetY + dyWorld));
    this.state.x = this.state.targetX;
    this.state.y = this.state.targetY;
    this.state.idleSinceUserInput = 0;
  }

  public zoomBy(deltaFactor: number): void {
    this.state.targetZoom = Math.max(0.36, Math.min(1.85, this.state.targetZoom * deltaFactor));
    this.state.idleSinceUserInput = 0;
  }

  public focusEventBrief(ev: CityEvent): void {
    if (this.state.mode === 'overview') return;
    this.state.eventFocusId = ev.id;
    this.state.eventFocusTimer = 5.5;
    this.state.targetX = ev.x;
    this.state.targetY = ev.y;
  }

  public addShake(amount: number): void {
    this.state.shake = Math.min(12, this.state.shake + amount);
  }

  public update(dt: number, taxi: Vehicle, latestEvent: CityEvent | null, simTime: number): void {
    const s = this.state;
    s.shake = Math.max(0, s.shake - dt * 28);

    if (!s.userDragging) {
      s.idleSinceUserInput += dt;
    }

    // Auto-return smoothly if user stopped panning for > 12s while in follow mode
    const freeOverride = s.idleSinceUserInput < 12;

    if (s.eventFocusTimer > 0 && latestEvent && s.mode === 'event') {
      s.eventFocusTimer -= dt;
      s.targetX = latestEvent.x;
      s.targetY = latestEvent.y;
      s.targetZoom = 1.05;
    } else if (!freeOverride) {
      switch (s.mode) {
        case 'follow': {
          // Slight velocity lookahead so taxi stays beautifully composed
          const leadX = taxi.phys.vx * 0.42;
          const leadY = taxi.phys.vy * 0.42;
          s.targetX = taxi.phys.x + leadX;
          s.targetY = taxi.phys.y + leadY;
          break;
        }
        case 'overview': {
          s.targetX = WORLD_WIDTH * 0.5;
          s.targetY = WORLD_HEIGHT * 0.5;
          break;
        }
        case 'district': {
          s.districtTimer += dt;
          if (s.districtTimer > 14) {
            s.districtTimer = 0;
            s.districtCycleIndex = (s.districtCycleIndex + 1) % DISTRICTS.length;
          }
          const d = DISTRICTS[s.districtCycleIndex];
          s.targetX = d.bounds.x + d.bounds.w * 0.5 + Math.sin(simTime * 0.2) * 90;
          s.targetY = d.bounds.y + d.bounds.h * 0.5 + Math.cos(simTime * 0.17) * 60;
          break;
        }
        case 'event': {
          if (latestEvent) {
            s.targetX = latestEvent.x;
            s.targetY = latestEvent.y;
            s.targetZoom = 1.04;
          } else {
            s.targetX = taxi.phys.x;
            s.targetY = taxi.phys.y;
          }
          break;
        }
        case 'cinematic': {
          const orbitR = 110;
          s.targetX = taxi.phys.x + Math.cos(simTime * 0.28) * orbitR;
          s.targetY = taxi.phys.y + Math.sin(simTime * 0.24) * orbitR * 0.7;
          s.targetZoom = 0.88 + Math.sin(simTime * 0.18) * 0.22;
          break;
        }
      }
    }

    const damp = Math.min(1, dt * 4.2);
    s.x += (s.targetX - s.x) * damp;
    s.y += (s.targetY - s.y) * damp;
    s.zoom += (s.targetZoom - s.zoom) * Math.min(1, dt * 4.8);
    // Keep camera roughly inside world bounds
    s.x = Math.max(180, Math.min(WORLD_WIDTH - 180, s.x));
    s.y = Math.max(140, Math.min(WORLD_HEIGHT - 140, s.y));
  }
}
