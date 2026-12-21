import { AudioManager } from './AudioManager';
import { CameraSystem } from './CameraSystem';
import { CityData, CityGenerator, getDistrictAt } from './CityGenerator';
import { CityRenderer } from './CityRenderer';
import { EconomySystem } from './EconomySystem';
import { EventSystem } from './EventSystem';
import { NavigationSystem } from './NavigationSystem';
import { PedestrianManager } from './PedestrianManager';
import { PerformanceManager } from './PerformanceManager';
import { SaveSystem } from './SaveSystem';
import { TaxiDispatch } from './TaxiDispatch';
import { TimeSystem } from './TimeSystem';
import { TrafficManager } from './TrafficManager';
import {
  CameraMode,
  CitySnapshot,
  HUDNotification,
  Particle,
  SkidMark,
  UpgradeKey,
  Vehicle,
  WeatherType,
} from './types';
import { VehicleAI } from './VehicleAI';
import { VehiclePhysics } from './VehiclePhysics';
import { WEATHER_LABELS, WeatherSystem } from './WeatherSystem';

export class GameEngine {
  private canvas: HTMLCanvasElement;
  private ctx: CanvasRenderingContext2D;
  private city: CityData;
  private nav = new NavigationSystem();
  private physics = new VehiclePhysics();
  private ai = new VehicleAI();
  private traffic = new TrafficManager();
  private pedMgr = new PedestrianManager();
  private dispatch = new TaxiDispatch();
  private events = new EventSystem();
  private weather = new WeatherSystem();
  private time = new TimeSystem();
  private camera = new CameraSystem();
  private audio = new AudioManager();
  private economy: EconomySystem;
  private saveSys = new SaveSystem();
  private perf = new PerformanceManager();
  private renderer = new CityRenderer();

  private taxi: Vehicle;
  private particles: Particle[] = [];
  private skidMarks: SkidMark[] = [];
  private notifications: HUDNotification[] = [];

  private rafId = 0;
  private lastTs = 0;
  private simTime = 0;
  private uiAccum = 0;
  private paused = false;
  private simSpeed = 1;
  private pspRetro = false;
  private notifCounter = 1;
  private saveAccum = 0;
  private onSnapshot: (snap: CitySnapshot) => void;

  // Input state for free observer camera drag
  private isDragging = false;
  private dragX = 0;
  private dragY = 0;
  private keys = new Set<string>();

  constructor(canvas: HTMLCanvasElement, onSnapshot: (snap: CitySnapshot) => void) {
    this.canvas = canvas;
    const ctx = canvas.getContext('2d');
    if (!ctx) throw new Error('Could not initialize 2D context');
    this.ctx = ctx;
    this.onSnapshot = onSnapshot;

    this.economy = new EconomySystem(this.saveSys.load());
    const gen = new CityGenerator();
    this.city = gen.generate(2006);

    // Pre-allocate pooled particles (PSP memory hygiene!)
    for (let i = 0; i < 120; i++) {
      this.particles.push({
        active: false,
        kind: 'smoke',
        x: 0,
        y: 0,
        vx: 0,
        vy: 0,
        life: 0,
        maxLife: 1,
        size: 4,
        color: '#94a3b8',
      });
    }

    this.taxi = this.traffic.createPlayerTaxi(this.city.network, this.nav, 0);
    this.applyUpgradesToTaxi();
    this.traffic.spawnInitialTraffic(this.city.network, this.nav, 0, 34);
    this.pedMgr.spawnInitial(this.city);

    this.camera.state.x = this.taxi.phys.x;
    this.camera.state.y = this.taxi.phys.y;
    this.camera.state.targetX = this.taxi.phys.x;
    this.camera.state.targetY = this.taxi.phys.y;

    this.pushNotification('Автономное такси вышло на линию', 'Наблюдайте за городом свободно', 'info', 5);
    this.bindInputs();
  }

  public start(): void {
    this.lastTs = performance.now();
    const tick = (now: number) => {
      const dtReal = Math.min(0.05, Math.max(0.001, (now - this.lastTs) / 1000));
      this.lastTs = now;
      this.perf.recordFrame(dtReal);

      this.handleKeyboardCamera(dtReal);
      if (!this.paused) {
        const dtSim = dtReal * this.simSpeed;
        this.stepSimulation(dtSim);
      } else {
        this.camera.update(dtReal, this.taxi, this.events.getLatestFocusEvent(), this.simTime);
      }

      this.renderFrame();

      this.uiAccum += dtReal;
      if (this.uiAccum >= 0.14) {
        this.uiAccum = 0;
        this.emitSnapshot();
      }
      this.rafId = requestAnimationFrame(tick);
    };
    this.rafId = requestAnimationFrame(tick);
  }

  public destroy(): void {
    cancelAnimationFrame(this.rafId);
    this.unbindInputs();
    this.saveSys.save(this.economy.state);
  }

  // Public controls exposed to minimal UI
  public setCameraMode(mode: CameraMode): void {
    this.camera.setMode(mode);
    this.emitSnapshot();
  }

  public setSimSpeed(speed: number): void {
    this.simSpeed = speed;
    this.emitSnapshot();
  }

  public togglePause(): void {
    this.paused = !this.paused;
    this.emitSnapshot();
  }

  public toggleAudio(): void {
    this.audio.toggle();
    this.emitSnapshot();
  }

  public togglePspRetro(): void {
    this.pspRetro = !this.pspRetro;
    this.emitSnapshot();
  }

  public cycleWeather(next?: WeatherType): void {
    const order: WeatherType[] = ['sunny', 'cloudy', 'rain', 'heavy_rain', 'fog', 'storm'];
    const target = next ?? order[(order.indexOf(this.weather.current) + 1) % order.length];
    this.weather.setWeather(target);
    this.pushNotification(`Погода: ${WEATHER_LABELS[target]}`, undefined, 'info', 3.5);
    this.emitSnapshot();
  }

  public buyUpgrade(key: UpgradeKey): boolean {
    const ok = this.economy.buyUpgrade(key);
    if (ok) {
      this.applyUpgradesToTaxi();
      this.saveSys.save(this.economy.state);
      this.pushNotification('Улучшение установлено', 'Характеристики такси обновлены', 'success', 3.5);
      this.emitSnapshot();
    }
    return ok;
  }

  public triggerManualEvent(): void {
    const ev = this.events.triggerEvent(
      (['accident', 'roadworks', 'ambulance', 'fire', 'police_stop'] as const)[
        Math.floor(Math.random() * 5)
      ],
      this.simTime,
      this.city.network,
      this.traffic,
      this.nav,
      this.pedMgr,
    );
    if (ev) {
      this.pushNotification(ev.title, ev.description, ev.severity === 'alert' ? 'alert' : 'warning', 5);
      this.camera.focusEventBrief(ev);
      this.emitSnapshot();
    }
  }

  private applyUpgradesToTaxi(): void {
    const u = this.economy.state.upgrades;
    this.taxi.maxSpeed = 195 + (u.engine - 1) * 18;
    this.taxi.accelPower = 178 + (u.engine - 1) * 20;
    this.taxi.brakePower = 285 + (u.brakes - 1) * 28;
  }

  private stepSimulation(dt: number): void {
    this.simTime += dt;
    this.time.update(dt);

    const wRes = this.weather.update(dt);
    if (wRes.changed) {
      this.pushNotification(`Погода меняется: ${WEATHER_LABELS[wRes.next]}`, undefined, 'info', 4);
    }
    if (wRes.thunder) {
      this.audio.playThunder();
    }

    this.city.network.updateLights(dt);
    this.city.network.decayCongestion(dt);

    this.perf.rebuildVehicleGrid(this.traffic.vehicles);
    this.perf.updateLOD(this.traffic.vehicles, this.pedMgr.pedestrians, this.camera.state.x, this.camera.state.y);

    const weatherGrip = this.weather.getGripMultiplier();
    const weatherSafety = this.weather.getSpeedSafetyFactor();
    const tireFactor = 1.0 + (this.economy.state.upgrades.tires - 1) * 0.08;
    const suspFactor = 1.0 + (this.economy.state.upgrades.suspension - 1) * 0.14;

    // 1. Update Taxi Dispatch
    let taxiHardBrake = false;
    const dispatchEvents = this.dispatch.update(
      dt,
      this.taxi,
      this.city.pois,
      this.city.network,
      this.nav,
      this.pedMgr,
      this.time.getPhase(),
      this.simTime,
      this.economy.state.upgrades,
      false,
    );
    for (const de of dispatchEvents) {
      this.handleDispatchEvent(de);
    }

    // 2. Update all vehicles (AI + Physics + Collisions)
    for (let i = 0; i < this.traffic.vehicles.length; i++) {
      const v = this.traffic.vehicles[i];
      const nearby = this.perf.getNearbyVehicles(v.phys.x, v.phys.y);
      const isTaxi = Boolean(v.isPlayerTaxi);

      const ctrl = this.ai.computeControls(
        v,
        dt,
        this.city.network,
        this.nav,
        nearby,
        this.pedMgr.pedestrians,
        weatherSafety,
        this.simTime,
        isTaxi ? this.dispatch.speedPrefMultiplier : 1.0,
        isTaxi ? this.dispatch.pullOverTarget : null,
        isTaxi ? this.dispatch.forceStop : false,
      );

      if (ctrl.rerouted && isTaxi) {
        this.pushNotification('Автопилот перестроил маршрут', 'Объезд препятствия впереди', 'warning', 4);
      }
      if (ctrl.reachedRouteEnd && !isTaxi) {
        this.traffic.assignNewRoute(v, this.city.network, this.nav, this.simTime);
      }
      if (ctrl.wantsHonk) {
        const d = Math.hypot(v.phys.x - this.camera.state.x, v.phys.y - this.camera.state.y);
        this.audio.playHorn(d);
      }

      // Accumulate light congestion penalty on edges with slow cars
      if (v.phys.speed < 25 && ctrl.blockedByTraffic && v.currentEdgeId) {
        const e = this.city.network.edges.get(v.currentEdgeId);
        if (e) e.congestionCost = Math.min(80, e.congestionCost + dt * 4);
      }

      const prevX = v.phys.x;
      const prevY = v.phys.y;
      const edge = v.currentEdgeId ? this.city.network.edges.get(v.currentEdgeId) : null;
      const physRes = this.physics.update(
        v,
        dt,
        ctrl.throttle,
        ctrl.brake,
        ctrl.steer,
        edge?.surface ?? 'asphalt',
        weatherGrip,
        isTaxi ? tireFactor : 1.0,
        isTaxi ? suspFactor : 1.0,
      );

      if (isTaxi && physRes.hardBraking) {
        taxiHardBrake = true;
      }

      // Tire skid marks on hard braking
      if (physRes.skidIntensity > 0.2 && v.lodZone === 0) {
        this.pushSkid(prevX, prevY, v.phys.x, v.phys.y, physRes.skidIntensity);
      }

      // Smoke on damaged/crashed/broken cars
      if ((v.incidentState === 'crashed' || v.phys.damage > 55) && v.lodZone <= 1) {
        v.smokeTimer -= dt;
        if (v.smokeTimer <= 0) {
          v.smokeTimer = 0.16;
          this.spawnParticle('smoke', v.phys.x, v.phys.y, (Math.random() - 0.5) * 14, -18 - Math.random() * 14, 1.4, 5, '#64748b');
        }
      }

      // Wet rain water spray behind fast cars
      if (this.weather.wetness > 0.5 && v.phys.speed > 75 && v.lodZone === 0 && Math.random() < dt * 12) {
        const bx = v.phys.x - Math.cos(v.phys.heading) * v.length * 0.45;
        const by = v.phys.y - Math.sin(v.phys.heading) * v.length * 0.45;
        this.spawnParticle('splash', bx, by, (Math.random() - 0.5) * 20, (Math.random() - 0.5) * 20, 0.35, 3, 'rgba(210,232,250,0.65)');
      }

      // Collision checks inside Zone 0/1
      if (v.lodZone <= 1) {
        for (let j = i + 1; j < this.traffic.vehicles.length; j++) {
          const other = this.traffic.vehicles[j];
          if (other.lodZone > 1) continue;
          const impact = this.physics.resolveCollision(v, other);
          if (impact > 42) {
            const dCam = Math.hypot(v.phys.x - this.camera.state.x, v.phys.y - this.camera.state.y);
            this.audio.playCrash(dCam);
            if (dCam < 500) this.camera.addShake(Math.min(6, impact * 0.04));
            this.spawnParticle('spark', (v.phys.x + other.phys.x) * 0.5, (v.phys.y + other.phys.y) * 0.5, (Math.random() - 0.5) * 90, (Math.random() - 0.5) * 90, 0.3, 3, '#fbbf24');
          }
        }
      }
    }

    // Notify passenger if hard braking happened
    if (taxiHardBrake && this.dispatch.activeOrder && this.dispatch.activeOrder.complaintTimer <= 0) {
      this.dispatch.activeOrder.satisfaction = Math.max(30, this.dispatch.activeOrder.satisfaction - 7);
      if (this.dispatch.activeOrder.type === 'nervous' || this.dispatch.activeOrder.type === 'family') {
        this.dispatch.activeOrder.complaintText = '«Осторожнее, резкое торможение!»';
        this.dispatch.activeOrder.complaintTimer = 4.2;
      }
    }

    // 3. Update pedestrians
    this.pedMgr.update(
      dt,
      this.city.network,
      this.city,
      this.traffic.vehicles,
      this.weather.isRaining(),
      this.time.getPedestrianMultiplier(),
    );

    // 4. Update systemic events
    const evRes = this.events.update(dt, this.simTime, this.city.network, this.traffic, this.nav, this.pedMgr);
    if (evRes.spawned) {
      this.pushNotification(
        evRes.spawned.title,
        evRes.spawned.description,
        evRes.spawned.severity === 'alert' ? 'alert' : evRes.spawned.severity === 'warning' ? 'warning' : 'info',
        5.5,
      );
    }

    // 5. Update particles & fade skid marks
    for (let i = 0; i < this.particles.length; i++) {
      const pt = this.particles[i];
      if (!pt.active) continue;
      pt.life -= dt;
      if (pt.life <= 0) {
        pt.active = false;
        continue;
      }
      pt.x += pt.vx * dt;
      pt.y += pt.vy * dt;
    }
    for (let i = this.skidMarks.length - 1; i >= 0; i--) {
      this.skidMarks[i].alpha -= dt * 0.045;
      if (this.skidMarks[i].alpha <= 0.01) this.skidMarks.splice(i, 1);
    }

    // 6. Fade HUD notifications
    for (let i = this.notifications.length - 1; i >= 0; i--) {
      this.notifications[i].ttl -= dt;
      if (this.notifications[i].ttl <= 0) this.notifications.splice(i, 1);
    }

    // 7. Update Camera & Spatial Audio
    this.camera.update(dt, this.taxi, this.events.getLatestFocusEvent(), this.simTime);
    this.audio.update(
      dt,
      this.camera.state.x,
      this.camera.state.y,
      this.taxi,
      this.traffic.vehicles,
      this.weather.rainIntensity,
      this.time.getTrafficMultiplier(),
    );

    // 8. Periodic autosave
    this.saveAccum += dt;
    if (this.saveAccum > 15) {
      this.saveAccum = 0;
      this.saveSys.save(this.economy.state);
    }
  }

  private handleDispatchEvent(de: ReturnType<TaxiDispatch['update']>[number]): void {
    switch (de.type) {
      case 'new_order':
        if (de.order) {
          this.pushNotification(
            `Новый заказ: ${de.order.name}`,
            `${de.order.typeLabel} · ${de.order.pickupPOI.name} → ${de.order.dropoffPOI.name}`,
            'info',
            4.8,
          );
        }
        break;
      case 'door_open':
      case 'door_close':
        this.audio.playDoorLatch();
        break;
      case 'trip_complete':
        if (de.payout !== undefined) {
          const tip = de.tip ?? 0;
          this.economy.addFare(de.payout, tip);
          this.audio.playFareChime();
          this.saveSys.save(this.economy.state);
          this.pushNotification(
            `Поездка завершена: +${de.payout + tip} ₽`,
            tip > 0 ? `Включая чаевые ${tip} ₽` : undefined,
            'success',
            4.5,
          );
        }
        break;
      case 'order_cancelled':
        this.economy.recordCancel();
        this.pushNotification('Пассажир отменил заказ', 'Ожидание оказалось слишком долгим', 'warning', 4);
        break;
      case 'heading_gas':
      case 'heading_service':
        if (de.message) this.pushNotification(de.message, undefined, 'warning', 4.5);
        break;
      case 'refueled':
        this.economy.spendMaintenance(140);
        if (de.message) this.pushNotification(de.message, 'Оплата топлива: 140 ₽', 'success', 4);
        break;
      case 'serviced':
        this.economy.spendMaintenance(220);
        if (de.message) this.pushNotification(de.message, 'Ремонт и шины: 220 ₽', 'success', 4);
        break;
      default:
        break;
    }
  }

  private renderFrame(): void {
    const rect = this.canvas.getBoundingClientRect();
    const dpr = this.pspRetro ? 0.85 : Math.min(2, window.devicePixelRatio || 1);
    const w = Math.max(320, Math.round(rect.width * dpr));
    const h = Math.max(200, Math.round(rect.height * dpr));
    if (this.canvas.width !== w || this.canvas.height !== h) {
      this.canvas.width = w;
      this.canvas.height = h;
    }
    this.ctx.setTransform(dpr, 0, 0, dpr, 0, 0);

    const lighting = this.time.getLighting(this.weather.cloudiness);
    const pickup =
      this.dispatch.state === 'heading_to_pickup' ||
      this.dispatch.state === 'waiting_for_passenger' ||
      this.dispatch.state === 'boarding'
        ? this.dispatch.activeOrder
          ? { x: this.dispatch.activeOrder.pickupPOI.curbX, y: this.dispatch.activeOrder.pickupPOI.curbY }
          : null
        : null;
    const dropoff =
      this.dispatch.state === 'heading_to_dropoff' || this.dispatch.state === 'alighting'
        ? this.dispatch.activeOrder
          ? { x: this.dispatch.activeOrder.dropoffPOI.curbX, y: this.dispatch.activeOrder.dropoffPOI.curbY }
          : null
        : null;

    this.renderer.render(
      this.ctx,
      rect.width,
      rect.height,
      this.city,
      this.traffic.vehicles,
      this.pedMgr.pedestrians,
      this.particles,
      this.skidMarks,
      this.events.events,
      this.camera.state,
      lighting,
      this.weather,
      this.simTime,
      pickup,
      dropoff,
      this.taxi,
    );
  }

  private spawnParticle(
    kind: Particle['kind'],
    x: number,
    y: number,
    vx: number,
    vy: number,
    maxLife: number,
    size: number,
    color: string,
  ): void {
    for (let i = 0; i < this.particles.length; i++) {
      const p = this.particles[i];
      if (!p.active) {
        p.active = true;
        p.kind = kind;
        p.x = x;
        p.y = y;
        p.vx = vx;
        p.vy = vy;
        p.life = maxLife;
        p.maxLife = maxLife;
        p.size = size;
        p.color = color;
        return;
      }
    }
  }

  private pushSkid(x1: number, y1: number, x2: number, y2: number, intensity: number): void {
    if (this.skidMarks.length > 90) this.skidMarks.shift();
    this.skidMarks.push({ x1, y1, x2, y2, alpha: intensity * 0.85, width: 3.2 });
  }

  private pushNotification(
    text: string,
    subtext: string | undefined,
    tone: HUDNotification['tone'],
    ttl: number,
  ): void {
    if (this.notifications.length >= 3) this.notifications.shift();
    this.notifications.push({
      id: `n_${this.notifCounter++}`,
      text,
      subtext,
      tone,
      ttl,
      maxTtl: ttl,
    });
  }

  private emitSnapshot(): void {
    const dist = getDistrictAt(this.camera.state.x, this.camera.state.y);
    this.onSnapshot({
      timeFormatted: this.time.getTimeFormatted(),
      dayName: this.time.getDayName(),
      timePhase: this.time.getPhase(),
      phaseLabel: this.time.getPhaseLabel(),
      weather: this.weather.current,
      weatherLabel: this.weather.getLabel(),
      districtName: dist.name,
      taxiSpeedKmh: Math.round(this.taxi.phys.speed * 0.34),
      taxiFuel: Math.round(this.taxi.phys.fuel),
      taxiCondition: Math.round(Math.max(0, 100 - this.taxi.phys.damage)),
      taxiTireHealth: Math.round(Math.max(0, 100 - this.taxi.phys.tireWear)),
      missionState: this.dispatch.state,
      missionLabel: this.dispatch.getMissionLabel(),
      activeOrder: this.dispatch.activeOrder ? { ...this.dispatch.activeOrder } : null,
      balance: this.economy.state.balance,
      completedTrips: this.economy.state.completedTrips,
      rating: this.economy.state.rating,
      upgrades: { ...this.economy.state.upgrades },
      cameraMode: this.camera.state.mode,
      simSpeed: this.simSpeed,
      paused: this.paused,
      audioEnabled: this.audio.enabled,
      pspRetro: this.pspRetro,
      notifications: [...this.notifications],
      activeEventsCount: this.events.events.length,
      trafficCount: this.traffic.vehicles.length,
      pedestrianCount: this.pedMgr.getActiveCount(),
      fps: this.perf.fps,
    });
  }

  // Input listeners for smooth free observation camera
  private onPointerDown = (e: PointerEvent) => {
    this.isDragging = true;
    this.camera.state.userDragging = true;
    this.dragX = e.clientX;
    this.dragY = e.clientY;
  };
  private onPointerMove = (e: PointerEvent) => {
    if (!this.isDragging) return;
    const dx = (this.dragX - e.clientX) / this.camera.state.zoom;
    const dy = (this.dragY - e.clientY) / this.camera.state.zoom;
    this.dragX = e.clientX;
    this.dragY = e.clientY;
    this.camera.panBy(dx, dy);
  };
  private onPointerUp = () => {
    this.isDragging = false;
    this.camera.state.userDragging = false;
  };
  private onWheel = (e: WheelEvent) => {
    e.preventDefault();
    this.camera.zoomBy(e.deltaY > 0 ? 0.9 : 1.11);
  };
  private onKeyDown = (e: KeyboardEvent) => {
    this.keys.add(e.key.toLowerCase());
    if (e.key === ' ') {
      e.preventDefault();
      this.togglePause();
    } else if (e.key === '1') this.setCameraMode('follow');
    else if (e.key === '2') this.setCameraMode('overview');
    else if (e.key === '3') this.setCameraMode('district');
    else if (e.key === '4') this.setCameraMode('event');
    else if (e.key === '5') this.setCameraMode('cinematic');
  };
  private onKeyUp = (e: KeyboardEvent) => {
    this.keys.delete(e.key.toLowerCase());
  };

  private handleKeyboardCamera(dt: number): void {
    const panSpeed = 420 / this.camera.state.zoom;
    let dx = 0;
    let dy = 0;
    if (this.keys.has('w') || this.keys.has('arrowup')) dy -= 1;
    if (this.keys.has('s') || this.keys.has('arrowdown')) dy += 1;
    if (this.keys.has('a') || this.keys.has('arrowleft')) dx -= 1;
    if (this.keys.has('d') || this.keys.has('arrowright')) dx += 1;
    if (dx !== 0 || dy !== 0) {
      this.camera.panBy(dx * panSpeed * dt, dy * panSpeed * dt);
    }
  }

  private bindInputs(): void {
    this.canvas.addEventListener('pointerdown', this.onPointerDown);
    window.addEventListener('pointermove', this.onPointerMove);
    window.addEventListener('pointerup', this.onPointerUp);
    this.canvas.addEventListener('wheel', this.onWheel, { passive: false });
    window.addEventListener('keydown', this.onKeyDown);
    window.addEventListener('keyup', this.onKeyUp);
  }

  private unbindInputs(): void {
    this.canvas.removeEventListener('pointerdown', this.onPointerDown);
    window.removeEventListener('pointermove', this.onPointerMove);
    window.removeEventListener('pointerup', this.onPointerUp);
    this.canvas.removeEventListener('wheel', this.onWheel);
    window.removeEventListener('keydown', this.onKeyDown);
    window.removeEventListener('keyup', this.onKeyUp);
  }
}
