import {
  CityData,
  RIVER_X_END,
  RIVER_X_START,
  ROUNDABOUT,
  WORLD_HEIGHT,
  WORLD_WIDTH,
} from './CityGenerator';
import { LightingPalette } from './TimeSystem';
import {
  Building,
  CameraState,
  CityEvent,
  Particle,
  Pedestrian,
  PropObject,
  SkidMark,
  Vehicle,
} from './types';
import { WeatherSystem } from './WeatherSystem';

export class CityRenderer {
  private asphaltPattern: CanvasPattern | null = null;
  private cobblePattern: CanvasPattern | null = null;
  private grassPattern: CanvasPattern | null = null;

  private ensurePatterns(ctx: CanvasRenderingContext2D): void {
    if (!this.asphaltPattern) {
      const c = document.createElement('canvas');
      c.width = 96;
      c.height = 96;
      const g = c.getContext('2d');
      if (g) {
        g.fillStyle = '#333842';
        g.fillRect(0, 0, 96, 96);
        for (let i = 0; i < 420; i++) {
          const x = (i * 37) % 96;
          const y = (i * 53) % 96;
          g.fillStyle = i % 2 === 0 ? 'rgba(255,255,255,0.035)' : 'rgba(0,0,0,0.07)';
          g.fillRect(x, y, 2, 2);
        }
        this.asphaltPattern = ctx.createPattern(c, 'repeat');
      }
    }
    if (!this.cobblePattern) {
      const c = document.createElement('canvas');
      c.width = 32;
      c.height = 32;
      const g = c.getContext('2d');
      if (g) {
        g.fillStyle = '#5a5047';
        g.fillRect(0, 0, 32, 32);
        g.strokeStyle = 'rgba(30,24,18,0.38)';
        g.lineWidth = 1;
        for (let y = 0; y < 32; y += 8) {
          const off = (y / 8) % 2 === 0 ? 0 : 8;
          for (let x = -8; x < 32; x += 16) {
            g.fillStyle = (x + y) % 16 === 0 ? '#685b50' : '#5e5248';
            g.fillRect(x + off + 1, y + 1, 14, 6);
            g.strokeRect(x + off, y, 16, 8);
          }
        }
        this.cobblePattern = ctx.createPattern(c, 'repeat');
      }
    }
    if (!this.grassPattern) {
      const c = document.createElement('canvas');
      c.width = 64;
      c.height = 64;
      const g = c.getContext('2d');
      if (g) {
        g.fillStyle = '#3f5b3b';
        g.fillRect(0, 0, 64, 64);
        for (let i = 0; i < 120; i++) {
          const x = (i * 23) % 64;
          const y = (i * 41) % 64;
          g.fillStyle = i % 3 === 0 ? 'rgba(130,175,100,0.09)' : 'rgba(20,38,18,0.09)';
          g.fillRect(x, y, 3, 2);
        }
        this.grassPattern = ctx.createPattern(c, 'repeat');
      }
    }
  }

  public render(
    ctx: CanvasRenderingContext2D,
    width: number,
    height: number,
    city: CityData,
    vehicles: Vehicle[],
    pedestrians: Pedestrian[],
    particles: Particle[],
    skidMarks: SkidMark[],
    events: CityEvent[],
    cam: CameraState,
    lighting: LightingPalette,
    weather: WeatherSystem,
    simTime: number,
    pickupTarget: { x: number; y: number } | null,
    dropoffTarget: { x: number; y: number } | null,
    taxi: Vehicle,
  ): void {
    this.ensurePatterns(ctx);

    const shakeX = cam.shake > 0.1 ? (Math.random() - 0.5) * cam.shake : 0;
    const shakeY = cam.shake > 0.1 ? (Math.random() - 0.5) * cam.shake : 0;

    // Background outer world fill
    ctx.fillStyle = '#1b222c';
    ctx.fillRect(0, 0, width, height);

    ctx.save();
    ctx.translate(width * 0.5 + shakeX, height * 0.5 + shakeY);
    ctx.scale(cam.zoom, cam.zoom);
    ctx.translate(-cam.x, -cam.y);

    // Compute visible world rectangle for culling (PSP optimization!)
    const halfW = width * 0.5 / cam.zoom + 160;
    const halfH = height * 0.5 / cam.zoom + 160;
    const minX = cam.x - halfW;
    const maxX = cam.x + halfW;
    const minY = cam.y - halfH;
    const maxY = cam.y + halfH;

    // 1. Base ground
    ctx.fillStyle = '#2c333c';
    ctx.fillRect(0, 0, WORLD_WIDTH, WORLD_HEIGHT);

    // 2. River channel with animated shimmer
    this.drawRiver(ctx, minY, maxY, simTime, lighting);

    // 3. Roads (asphalt / cobblestone + roundabout)
    this.drawRoads(ctx, city, minX, maxX, minY, maxY, weather.wetness);

    // 4. Sidewalks, parks, plazas & parking bays
    this.drawSidewalksAndParks(ctx, city, minX, maxX, minY, maxY);

    // 5. Bridges over the river
    this.drawBridges(ctx, city);

    // 6. Tire skid marks
    this.drawSkidMarks(ctx, skidMarks, minX, maxX, minY, maxY);

    // 7. Crosswalks & active taxi GPS route line
    this.drawCrosswalks(ctx, city, minX, maxX, minY, maxY);
    this.drawTaxiRoute(ctx, city, taxi, pickupTarget, dropoffTarget, simTime);

    // 8. Roadworks / blocked event ground cones & hazard beacons
    this.drawEventOverlays(ctx, events, simTime);

    // 9. Low ground props (fountains, benches, parked cars, pumps, tables)
    this.drawProps(ctx, city.props, minX, maxX, minY, maxY, simTime);

    // 10. Wet road streetlight puddle reflections (when raining or wet evening!)
    if (weather.wetness > 0.2 && lighting.lampsOn) {
      this.drawWetReflections(ctx, city, minX, maxX, minY, maxY, weather.wetness, lighting.lampIntensity);
    }

    // 11. Vehicles sorted by Y for crisp overlap + headlight cones
    this.drawVehicleHeadlights(ctx, vehicles, minX, maxX, minY, maxY, lighting, weather.wetness);
    this.drawVehicles(ctx, vehicles, minX, maxX, minY, maxY, lighting, simTime);

    // 12. Pedestrians (with umbrellas in rain)
    this.drawPedestrians(ctx, pedestrians, minX, maxX, minY, maxY, lighting);

    // 13. Particles (smoke, sparks, splashes)
    this.drawParticles(ctx, particles, minX, maxX, minY, maxY);

    // 14. Extruded 2.5D Buildings (parallax away from camera!)
    this.drawBuildings(ctx, city.buildings, cam, minX, maxX, minY, maxY, lighting);

    // 15. Trees & tall lamps canopy on top of low props
    this.drawCanopyProps(ctx, city.props, minX, maxX, minY, maxY, lighting);

    // 16. Traffic light poles & crisp lenses
    this.drawTrafficLights(ctx, city, minX, maxX, minY, maxY, lighting);

    // 17. Warm sodium streetlight pools at evening/night
    if (lighting.lampsOn && lighting.lampIntensity > 0.08) {
      this.drawStreetlampGlows(ctx, city.props, minX, maxX, minY, maxY, lighting.lampIntensity);
    }

    ctx.restore();

    // 18. Screen-space Atmospheric Time-of-Day Grading
    if (lighting.ambientAlpha > 0.01) {
      ctx.save();
      ctx.fillStyle = lighting.ambientOverlay;
      ctx.globalAlpha = lighting.ambientAlpha;
      ctx.fillRect(0, 0, width, height);
      ctx.restore();
    }

    // 19. Screen-space Fog haze
    if (weather.fogIntensity > 0.02) {
      ctx.save();
      ctx.fillStyle = `rgba(182, 194, 206, ${weather.fogIntensity * 0.34})`;
      ctx.fillRect(0, 0, width, height);
      ctx.restore();
    }

    // 20. Screen-space Rain streaks (pooled)
    if (weather.rainIntensity > 0.04) {
      ctx.save();
      const count = Math.floor(weather.rainDrops.length * weather.rainIntensity);
      const windX = weather.current === 'storm' ? 6 : 3;
      ctx.strokeStyle = `rgba(210, 228, 248, ${0.26 + weather.rainIntensity * 0.25})`;
      ctx.lineWidth = weather.current === 'heavy_rain' || weather.current === 'storm' ? 1.4 : 1.0;
      ctx.beginPath();
      for (let i = 0; i < count; i++) {
        const d = weather.rainDrops[i];
        const sx = d.x * width;
        const sy = d.y * height;
        ctx.moveTo(sx, sy);
        ctx.lineTo(sx - windX, sy - d.len);
      }
      ctx.stroke();
      ctx.restore();
    }

    // 21. Thunderstorm lightning flash
    if (weather.lightningFlash > 0.01) {
      ctx.save();
      ctx.fillStyle = `rgba(225, 238, 255, ${weather.lightningFlash * 0.45})`;
      ctx.fillRect(0, 0, width, height);
      ctx.restore();
    }

    // 22. Subtle cinematic vignette (mid-2000s GTA/PSP atmosphere)
    const grad = ctx.createRadialGradient(
      width * 0.5,
      height * 0.5,
      Math.min(width, height) * 0.34,
      width * 0.5,
      height * 0.5,
      Math.max(width, height) * 0.72,
    );
    grad.addColorStop(0, 'rgba(0,0,0,0)');
    grad.addColorStop(1, 'rgba(6,10,18,0.44)');
    ctx.fillStyle = grad;
    ctx.fillRect(0, 0, width, height);
  }

  private drawRiver(
    ctx: CanvasRenderingContext2D,
    minY: number,
    maxY: number,
    simTime: number,
    lighting: LightingPalette,
  ): void {
    const rw = RIVER_X_END - RIVER_X_START;
    const y0 = Math.max(0, minY);
    const y1 = Math.min(WORLD_HEIGHT, maxY);

    // Concrete embankment wall
    ctx.fillStyle = '#5a6068';
    ctx.fillRect(RIVER_X_START - 14, y0, rw + 28, y1 - y0);

    // Deep river water gradient
    const wg = ctx.createLinearGradient(RIVER_X_START, 0, RIVER_X_END, 0);
    wg.addColorStop(0, '#1c3b4d');
    wg.addColorStop(0.5, '#255269');
    wg.addColorStop(1, '#1a3647');
    ctx.fillStyle = wg;
    ctx.fillRect(RIVER_X_START, y0, rw, y1 - y0);

    // Shimmer ripples
    ctx.strokeStyle = lighting.lampsOn ? 'rgba(255, 198, 120, 0.16)' : 'rgba(205, 232, 248, 0.16)';
    ctx.lineWidth = 2;
    const startStep = Math.floor(y0 / 48) * 48;
    for (let y = startStep; y < y1; y += 48) {
      const drift = (y + simTime * 28) % (y1 - y0 + 96);
      const ry = y0 + drift - 48;
      const rx = RIVER_X_START + 22 + Math.sin(y * 0.09 + simTime * 0.6) * 28;
      ctx.beginPath();
      ctx.moveTo(rx, ry);
      ctx.lineTo(rx + 42, ry);
      ctx.stroke();
    }
  }

  private drawRoads(
    ctx: CanvasRenderingContext2D,
    city: CityData,
    minX: number,
    maxX: number,
    minY: number,
    maxY: number,
    wetness: number,
  ): void {
    const drawnPairs = new Set<string>();
    const edges = city.network.edgeList;

    // Road base fills
    for (let i = 0; i < edges.length; i++) {
      const e = edges[i];
      if (e.isRoundabout) continue;
      if (Math.max(e.cx1, e.cx2) < minX - 100 || Math.min(e.cx1, e.cx2) > maxX + 100) continue;
      if (Math.max(e.cy1, e.cy2) < minY - 100 || Math.min(e.cy1, e.cy2) > maxY + 100) continue;

      const pairKey = e.from < e.to ? `${e.from}|${e.to}` : `${e.to}|${e.from}`;
      if (drawnPairs.has(pairKey)) continue;
      drawnPairs.add(pairKey);

      ctx.strokeStyle =
        e.surface === 'cobble'
          ? this.cobblePattern ?? '#5b5148'
          : this.asphaltPattern ?? '#343942';
      ctx.lineWidth = e.roadWidth;
      ctx.lineCap = 'square';
      ctx.beginPath();
      ctx.moveTo(e.cx1, e.cy1);
      ctx.lineTo(e.cx2, e.cy2);
      ctx.stroke();

      // Subtle wet asphalt darkened specular tint
      if (wetness > 0.1) {
        ctx.strokeStyle = `rgba(18, 28, 42, ${wetness * 0.28})`;
        ctx.lineWidth = e.roadWidth - 4;
        ctx.beginPath();
        ctx.moveTo(e.cx1, e.cy1);
        ctx.lineTo(e.cx2, e.cy2);
        ctx.stroke();
      }

      // Crisp road markings
      if (!e.oneWay && e.surface !== 'cobble') {
        ctx.strokeStyle = 'rgba(244, 210, 120, 0.52)';
        ctx.lineWidth = 2;
        ctx.setLineDash([16, 16]);
        ctx.beginPath();
        ctx.moveTo(e.cx1, e.cy1);
        ctx.lineTo(e.cx2, e.cy2);
        ctx.stroke();
        ctx.setLineDash([]);
      } else if (e.oneWay) {
        // Subtle one-way arrow Chevron in old town
        const mx = (e.cx1 + e.cx2) * 0.5;
        const my = (e.cy1 + e.cy2) * 0.5;
        ctx.save();
        ctx.translate(mx, my);
        ctx.rotate(e.heading);
        ctx.strokeStyle = 'rgba(255,255,255,0.28)';
        ctx.lineWidth = 2.2;
        ctx.beginPath();
        ctx.moveTo(-10, -7);
        ctx.lineTo(4, 0);
        ctx.lineTo(-10, 7);
        ctx.stroke();
        ctx.restore();
      }
    }

    // Roundabout ring surface + central monument island
    if (
      ROUNDABOUT.cx + 220 > minX &&
      ROUNDABOUT.cx - 220 < maxX &&
      ROUNDABOUT.cy + 220 > minY &&
      ROUNDABOUT.cy - 220 < maxY
    ) {
      ctx.strokeStyle = this.asphaltPattern ?? '#343942';
      ctx.lineWidth = ROUNDABOUT.roadWidth;
      ctx.beginPath();
      ctx.arc(ROUNDABOUT.cx, ROUNDABOUT.cy, ROUNDABOUT.radius, 0, Math.PI * 2);
      ctx.stroke();

      // Dashed ring lane guide
      ctx.strokeStyle = 'rgba(255,255,255,0.22)';
      ctx.lineWidth = 2;
      ctx.setLineDash([14, 14]);
      ctx.beginPath();
      ctx.arc(ROUNDABOUT.cx, ROUNDABOUT.cy, ROUNDABOUT.radius, 0, Math.PI * 2);
      ctx.stroke();
      ctx.setLineDash([]);

      // Inner curb + lawn + central fountain monument
      const ir = ROUNDABOUT.radius - ROUNDABOUT.roadWidth * 0.5;
      ctx.fillStyle = '#9aa0a6';
      ctx.beginPath();
      ctx.arc(ROUNDABOUT.cx, ROUNDABOUT.cy, ir, 0, Math.PI * 2);
      ctx.fill();

      ctx.fillStyle = this.grassPattern ?? '#44633e';
      ctx.beginPath();
      ctx.arc(ROUNDABOUT.cx, ROUNDABOUT.cy, ir - 8, 0, Math.PI * 2);
      ctx.fill();

      // Fountain basin
      ctx.fillStyle = '#cbd5e1';
      ctx.beginPath();
      ctx.arc(ROUNDABOUT.cx, ROUNDABOUT.cy, 34, 0, Math.PI * 2);
      ctx.fill();
      ctx.fillStyle = '#38bdf8';
      ctx.beginPath();
      ctx.arc(ROUNDABOUT.cx, ROUNDABOUT.cy, 27, 0, Math.PI * 2);
      ctx.fill();
      ctx.fillStyle = '#f8fafc';
      ctx.beginPath();
      ctx.arc(ROUNDABOUT.cx, ROUNDABOUT.cy, 7, 0, Math.PI * 2);
      ctx.fill();
    }
  }

  private drawSidewalksAndParks(
    ctx: CanvasRenderingContext2D,
    city: CityData,
    minX: number,
    maxX: number,
    minY: number,
    maxY: number,
  ): void {
    for (const sw of city.sidewalkPolys) {
      if (sw.x + sw.w < minX || sw.x > maxX || sw.y + sw.h < minY || sw.y > maxY) continue;
      // Curb border
      ctx.fillStyle = sw.isCobble ? '#9e9283' : '#8b9096';
      ctx.fillRect(sw.x, sw.y, sw.w, sw.h);
      // Inner sidewalk slab
      ctx.fillStyle = sw.isCobble ? '#b4a693' : '#737980';
      ctx.fillRect(sw.x + 3, sw.y + 3, sw.w - 6, sw.h - 6);
    }

    for (const pk of city.parks) {
      if (pk.x + pk.w < minX || pk.x > maxX || pk.y + pk.h < minY || pk.y > maxY) continue;
      if (pk.isPlaza) {
        ctx.fillStyle = '#aba193';
        ctx.fillRect(pk.x, pk.y, pk.w, pk.h);
        ctx.strokeStyle = 'rgba(70,60,48,0.22)';
        ctx.lineWidth = 1;
        for (let gx = pk.x; gx < pk.x + pk.w; gx += 28) {
          ctx.beginPath();
          ctx.moveTo(gx, pk.y);
          ctx.lineTo(gx, pk.y + pk.h);
          ctx.stroke();
        }
      } else {
        ctx.fillStyle = this.grassPattern ?? '#3e5e38';
        ctx.fillRect(pk.x, pk.y, pk.w, pk.h);
        // Cross park walking paths
        ctx.fillStyle = '#b4aa98';
        ctx.fillRect(pk.x + pk.w * 0.5 - 12, pk.y, 24, pk.h);
        ctx.fillRect(pk.x, pk.y + pk.h * 0.5 - 12, pk.w, 24);
      }
    }

    for (const lot of city.parkingLots) {
      if (lot.x + lot.w < minX || lot.x > maxX || lot.y + lot.h < minY || lot.y > maxY) continue;
      ctx.fillStyle = '#3b4048';
      ctx.fillRect(lot.x, lot.y, lot.w, lot.h);
      ctx.strokeStyle = 'rgba(255,255,255,0.45)';
      ctx.lineWidth = 1.5;
      for (let x = lot.x + 24; x < lot.x + lot.w - 16; x += 48) {
        ctx.beginPath();
        ctx.moveTo(x, lot.y + 4);
        ctx.lineTo(x, lot.y + lot.h - 4);
        ctx.stroke();
      }
    }
  }

  private drawBridges(ctx: CanvasRenderingContext2D, city: CityData): void {
    for (const br of city.bridges) {
      const half = br.width * 0.5;
      // Drop shadow onto river
      ctx.fillStyle = 'rgba(8, 16, 26, 0.45)';
      ctx.fillRect(br.xStart, br.y + half - 2, br.xEnd - br.xStart, 16);
      // Bridge side railings & truss girders
      ctx.fillStyle = '#9aa3ad';
      ctx.fillRect(br.xStart, br.y - half - 8, br.xEnd - br.xStart, 8);
      ctx.fillRect(br.xStart, br.y + half, br.xEnd - br.xStart, 8);
      // Truss crossbeams
      ctx.fillStyle = '#68737f';
      for (let x = br.xStart + 16; x < br.xEnd - 10; x += 36) {
        ctx.fillRect(x, br.y - half - 10, 6, 12);
        ctx.fillRect(x, br.y + half - 2, 6, 12);
      }
    }
  }

  private drawSkidMarks(
    ctx: CanvasRenderingContext2D,
    skids: SkidMark[],
    minX: number,
    maxX: number,
    minY: number,
    maxY: number,
  ): void {
    ctx.lineCap = 'round';
    for (let i = 0; i < skids.length; i++) {
      const s = skids[i];
      if (s.alpha <= 0.01) continue;
      if (s.x1 < minX || s.x1 > maxX || s.y1 < minY || s.y1 > maxY) continue;
      ctx.strokeStyle = `rgba(12, 12, 14, ${s.alpha * 0.52})`;
      ctx.lineWidth = s.width;
      ctx.beginPath();
      ctx.moveTo(s.x1, s.y1);
      ctx.lineTo(s.x2, s.y2);
      ctx.stroke();
    }
  }

  private drawCrosswalks(
    ctx: CanvasRenderingContext2D,
    city: CityData,
    minX: number,
    maxX: number,
    minY: number,
    maxY: number,
  ): void {
    ctx.fillStyle = 'rgba(236, 240, 244, 0.62)';
    for (let i = 0; i < city.network.crosswalks.length; i++) {
      const cw = city.network.crosswalks[i];
      if (cw.cx < minX || cw.cx > maxX || cw.cy < minY || cw.cy > maxY) continue;
      const stripes = 6;
      for (let s = 0; s < stripes; s++) {
        const t = (s + 0.5) / stripes - 0.5;
        const sx = cw.cx + cw.nx * (t * cw.width);
        const sy = cw.cy + cw.ny * (t * cw.width);
        ctx.save();
        ctx.translate(sx, sy);
        ctx.rotate(Math.atan2(cw.ny, cw.nx));
        ctx.fillRect(-3.5, -10, 7, 20);
        ctx.restore();
      }
    }
  }

  private drawTaxiRoute(
    ctx: CanvasRenderingContext2D,
    city: CityData,
    taxi: Vehicle,
    pickupTarget: { x: number; y: number } | null,
    dropoffTarget: { x: number; y: number } | null,
    simTime: number,
  ): void {
    if (!taxi.routeEdgeIds.length) return;
    const activeTarget = dropoffTarget ?? pickupTarget;
    if (!activeTarget) return;

    ctx.save();
    ctx.strokeStyle = dropoffTarget
      ? 'rgba(245, 179, 26, 0.52)'
      : 'rgba(56, 189, 248, 0.52)';
    ctx.lineWidth = 5;
    ctx.lineJoin = 'round';
    ctx.lineCap = 'round';
    ctx.setLineDash([12, 10]);
    ctx.lineDashOffset = -simTime * 28;
    ctx.beginPath();
    ctx.moveTo(taxi.phys.x, taxi.phys.y);
    for (let i = Math.max(0, taxi.routeIndex); i < taxi.routeEdgeIds.length; i++) {
      const e = city.network.edges.get(taxi.routeEdgeIds[i]);
      if (!e) continue;
      ctx.lineTo(e.bx, e.by);
    }
    ctx.stroke();
    ctx.setLineDash([]);

    // Pulsing subtle beacon ring at target curb
    const pulse = 1 + Math.sin(simTime * 4.5) * 0.18;
    ctx.strokeStyle = dropoffTarget ? '#f5b31a' : '#38bdf8';
    ctx.lineWidth = 2.5;
    ctx.beginPath();
    ctx.arc(activeTarget.x, activeTarget.y, 16 * pulse, 0, Math.PI * 2);
    ctx.stroke();
    ctx.restore();
  }

  private drawEventOverlays(ctx: CanvasRenderingContext2D, events: CityEvent[], simTime: number): void {
    for (const ev of events) {
      if (ev.kind === 'roadworks') {
        const blink = Math.sin(simTime * 8) > 0;
        for (let i = -2; i <= 2; i++) {
          ctx.fillStyle = '#f97316';
          ctx.beginPath();
          ctx.arc(ev.x + i * 16, ev.y - 12, 4.5, 0, Math.PI * 2);
          ctx.fill();
          ctx.fillStyle = '#fff';
          ctx.beginPath();
          ctx.arc(ev.x + i * 16, ev.y - 12, 1.8, 0, Math.PI * 2);
          ctx.fill();
        }
        ctx.fillStyle = blink ? '#fbbf24' : '#92400e';
        ctx.fillRect(ev.x - 18, ev.y - 3, 36, 6);
      } else if (ev.kind === 'accident') {
        const pulse = Math.sin(simTime * 6) * 0.5 + 0.5;
        ctx.strokeStyle = `rgba(239, 68, 68, ${0.35 + pulse * 0.45})`;
        ctx.lineWidth = 2.5;
        ctx.beginPath();
        ctx.arc(ev.x, ev.y, 26 + pulse * 14, 0, Math.PI * 2);
        ctx.stroke();
      }
    }
  }

  private drawProps(
    ctx: CanvasRenderingContext2D,
    props: PropObject[],
    minX: number,
    maxX: number,
    minY: number,
    maxY: number,
    simTime: number,
  ): void {
    for (let i = 0; i < props.length; i++) {
      const p = props[i];
      if (p.kind === 'tree' || p.kind === 'lamp') continue;
      if (p.x < minX - 40 || p.x > maxX + 40 || p.y < minY - 40 || p.y > maxY + 40) continue;

      if (p.kind === 'fountain') {
        ctx.fillStyle = '#cbd5e1';
        ctx.beginPath();
        ctx.arc(p.x, p.y, p.radius, 0, Math.PI * 2);
        ctx.fill();
        ctx.fillStyle = '#0ea5e9';
        ctx.beginPath();
        ctx.arc(p.x, p.y, p.radius - 6, 0, Math.PI * 2);
        ctx.fill();
        const ring = 6 + ((simTime * 12) % (p.radius - 12));
        ctx.strokeStyle = 'rgba(255,255,255,0.45)';
        ctx.lineWidth = 1.5;
        ctx.beginPath();
        ctx.arc(p.x, p.y, ring, 0, Math.PI * 2);
        ctx.stroke();
      } else if (p.kind === 'statue') {
        ctx.fillStyle = '#9ca3af';
        ctx.fillRect(p.x - 14, p.y - 14, 28, 28);
        ctx.fillStyle = '#52525b';
        ctx.beginPath();
        ctx.arc(p.x, p.y, 7, 0, Math.PI * 2);
        ctx.fill();
      } else if (p.kind === 'bench') {
        ctx.save();
        ctx.translate(p.x, p.y);
        ctx.rotate(p.angle);
        ctx.fillStyle = '#7c4d2f';
        ctx.fillRect(-14, -4, 28, 8);
        ctx.restore();
      } else if (p.kind === 'bus_shelter') {
        ctx.fillStyle = 'rgba(15, 23, 42, 0.32)';
        ctx.fillRect(p.x - 20, p.y - 6, 44, 16);
        ctx.fillStyle = '#1e3a5f';
        ctx.fillRect(p.x - 22, p.y - 9, 44, 14);
        ctx.strokeStyle = '#38bdf8';
        ctx.lineWidth = 1.5;
        ctx.strokeRect(p.x - 22, p.y - 9, 44, 14);
      } else if (p.kind === 'pump') {
        ctx.fillStyle = '#e5e7eb';
        ctx.fillRect(p.x - 6, p.y - 4, 12, 8);
        ctx.fillStyle = '#d97706';
        ctx.fillRect(p.x - 4, p.y - 2, 8, 4);
      } else if (p.kind === 'umbrella_table') {
        ctx.fillStyle = 'rgba(0,0,0,0.22)';
        ctx.beginPath();
        ctx.arc(p.x + 3, p.y + 4, p.radius, 0, Math.PI * 2);
        ctx.fill();
        ctx.fillStyle = p.color ?? '#dc2626';
        ctx.beginPath();
        ctx.arc(p.x, p.y, p.radius, 0, Math.PI * 2);
        ctx.fill();
        ctx.fillStyle = 'rgba(255,255,255,0.45)';
        ctx.beginPath();
        ctx.arc(p.x, p.y, 3, 0, Math.PI * 2);
        ctx.fill();
      } else if (p.kind === 'parked_car') {
        ctx.save();
        ctx.translate(p.x, p.y);
        ctx.rotate(p.angle);
        ctx.fillStyle = 'rgba(0,0,0,0.32)';
        ctx.fillRect(-19, -8, 40, 20);
        ctx.fillStyle = p.color ?? '#475569';
        ctx.fillRect(-20, -10, 40, 20);
        ctx.fillStyle = 'rgba(18, 28, 38, 0.72)';
        ctx.fillRect(-10, -8, 22, 16);
        if (p.secondaryColor) {
          ctx.fillStyle = p.secondaryColor;
          ctx.fillRect(-3, -10, 6, 20);
        }
        ctx.restore();
      } else if (p.kind === 'crane') {
        ctx.save();
        ctx.translate(p.x, p.y);
        ctx.rotate(p.angle + Math.sin(simTime * 0.25) * 0.14);
        ctx.fillStyle = '#d97706';
        ctx.fillRect(-12, -12, 24, 24);
        ctx.fillRect(-8, -3, 120, 6);
        ctx.restore();
      }
    }
  }

  private drawWetReflections(
    ctx: CanvasRenderingContext2D,
    city: CityData,
    minX: number,
    maxX: number,
    minY: number,
    maxY: number,
    wetness: number,
    lampIntensity: number,
  ): void {
    const a = wetness * lampIntensity * 0.22;
    for (let i = 0; i < city.props.length; i++) {
      const p = city.props[i];
      if (p.kind !== 'lamp') continue;
      if (p.x < minX - 60 || p.x > maxX + 60 || p.y < minY - 60 || p.y > maxY + 60) continue;
      const g = ctx.createRadialGradient(p.x, p.y, 4, p.x, p.y, 58);
      g.addColorStop(0, `rgba(255, 196, 108, ${a})`);
      g.addColorStop(1, 'rgba(255, 196, 108, 0)');
      ctx.fillStyle = g;
      ctx.beginPath();
      ctx.arc(p.x, p.y, 58, 0, Math.PI * 2);
      ctx.fill();
    }
  }

  private drawVehicleHeadlights(
    ctx: CanvasRenderingContext2D,
    vehicles: Vehicle[],
    minX: number,
    maxX: number,
    minY: number,
    maxY: number,
    lighting: LightingPalette,
    wetness: number,
  ): void {
    if (!lighting.headlightsOn && wetness < 0.35) return;
    const beamAlpha = lighting.headlightsOn ? Math.max(0.16, lighting.lampIntensity * 0.34) : 0.08;

    for (let i = 0; i < vehicles.length; i++) {
      const v = vehicles[i];
      if (v.lodZone >= 2) continue;
      if (v.phys.x < minX - 120 || v.phys.x > maxX + 120 || v.phys.y < minY - 120 || v.phys.y > maxY + 120) continue;

      ctx.save();
      ctx.translate(v.phys.x, v.phys.y);
      ctx.rotate(v.phys.heading);

      const frontX = v.length * 0.5;
      const grad = ctx.createLinearGradient(frontX, 0, frontX + 112, 0);
      grad.addColorStop(0, `rgba(255, 240, 190, ${beamAlpha})`);
      grad.addColorStop(1, 'rgba(255, 240, 190, 0)');
      ctx.fillStyle = grad;
      ctx.beginPath();
      ctx.moveTo(frontX, -v.width * 0.36);
      ctx.lineTo(frontX + 112, -32);
      ctx.lineTo(frontX + 112, 32);
      ctx.lineTo(frontX, v.width * 0.36);
      ctx.closePath();
      ctx.fill();

      // Rear brake glow on wet roads
      if (v.braking) {
        const bg = ctx.createRadialGradient(-frontX - 4, 0, 2, -frontX - 4, 0, 28);
        bg.addColorStop(0, `rgba(239, 68, 68, ${0.32 + wetness * 0.25})`);
        bg.addColorStop(1, 'rgba(239, 68, 68, 0)');
        ctx.fillStyle = bg;
        ctx.beginPath();
        ctx.arc(-frontX - 4, 0, 28, 0, Math.PI * 2);
        ctx.fill();
      }
      ctx.restore();
    }
  }

  private drawVehicles(
    ctx: CanvasRenderingContext2D,
    vehicles: Vehicle[],
    minX: number,
    maxX: number,
    minY: number,
    maxY: number,
    lighting: LightingPalette,
    simTime: number,
  ): void {
    for (let i = 0; i < vehicles.length; i++) {
      const v = vehicles[i];
      if (v.phys.x < minX - 80 || v.phys.x > maxX + 80 || v.phys.y < minY - 80 || v.phys.y > maxY + 80) continue;

      const p = v.phys;
      const hl = v.length * 0.5;
      const hw = v.width * 0.5;

      // Ground contact shadow shifted by sun angle + subtle suspension pitch/roll
      ctx.save();
      ctx.translate(p.x + lighting.shadowOffsetX * 0.32, p.y + lighting.shadowOffsetY * 0.32);
      ctx.rotate(p.heading);
      ctx.fillStyle = `rgba(8, 12, 18, ${lighting.shadowAlpha + 0.14})`;
      ctx.fillRect(-hl, -hw, v.length, v.width);
      ctx.restore();

      ctx.save();
      ctx.translate(p.x + p.vib * 0.4, p.y + p.vib * 0.4);
      ctx.rotate(p.heading);
      // Visual pitch/roll illusion using subtle scale/offset
      ctx.translate(-p.pitch * 1.4, p.roll * 1.5);

      // Front turning wheels (for cars/taxis/buses/trucks)
      if (v.kind !== 'motorcycle') {
        const wheelPositions = [
          [hl - 8, -hw - 1, p.steerAngle],
          [hl - 8, hw + 1, p.steerAngle],
          [-hl + 9, -hw - 1, 0],
          [-hl + 9, hw + 1, 0],
        ];
        ctx.fillStyle = '#0f172a';
        for (const [wx, wy, ang] of wheelPositions) {
          ctx.save();
          ctx.translate(wx, wy);
          ctx.rotate(ang);
          ctx.fillRect(-4.5, -2.2, 9, 4.4);
          ctx.restore();
        }
      }

      // Animated swinging right passenger door on Taxi!
      if (v.doorOpenRight > 0.04) {
        ctx.save();
        ctx.translate(4, hw - 1);
        ctx.rotate(v.doorOpenRight * 0.92);
        ctx.fillStyle = v.color;
        ctx.fillRect(-10, 0, 14, 3);
        ctx.restore();
      }

      // Vehicle Body Silhouette
      ctx.fillStyle = v.color;
      ctx.beginPath();
      ctx.roundRect(-hl, -hw, v.length, v.width, v.kind === 'motorcycle' ? 5 : 4.5);
      ctx.fill();

      // Subtle highlight outline for crisp PSP-style readability
      ctx.strokeStyle = v.isPlayerTaxi ? '#fef08a' : 'rgba(0,0,0,0.45)';
      ctx.lineWidth = v.isPlayerTaxi ? 1.6 : 1;
      ctx.stroke();

      // Vehicle-specific details
      if (v.kind === 'motorcycle') {
        // Rider helmet & jacket
        ctx.fillStyle = '#1e293b';
        ctx.beginPath();
        ctx.ellipse(-2, 0, 6, 4.5, 0, 0, Math.PI * 2);
        ctx.fill();
        ctx.fillStyle = v.secondaryColor;
        ctx.beginPath();
        ctx.arc(2, 0, 3.8, 0, Math.PI * 2);
        ctx.fill();
      } else if (v.kind === 'bus') {
        // Windshield & roof AC units
        ctx.fillStyle = '#0f172a';
        ctx.fillRect(hl - 7, -hw + 2, 5, v.width - 4);
        ctx.fillStyle = '#dce3ea';
        ctx.fillRect(-hl + 6, -hw + 3, v.length - 18, v.width - 6);
        ctx.fillStyle = '#94a3b8';
        ctx.fillRect(-16, -6, 12, 12);
        ctx.fillRect(6, -6, 12, 12);
      } else if (v.kind === 'truck') {
        // Cab + cargo container
        ctx.fillStyle = v.secondaryColor;
        ctx.fillRect(hl - 16, -hw + 1, 15, v.width - 2);
        ctx.fillStyle = '#0f172a';
        ctx.fillRect(hl - 6, -hw + 3, 4, v.width - 6);
        ctx.fillStyle = v.color;
        ctx.fillRect(-hl + 1, -hw + 1, v.length - 20, v.width - 2);
        ctx.strokeStyle = 'rgba(0,0,0,0.22)';
        ctx.strokeRect(-hl + 1, -hw + 1, v.length - 20, v.width - 2);
      } else {
        // Sedan / Taxi / Van / Police / Ambulance / Fire
        ctx.fillStyle = '#162230';
        ctx.fillRect(-hl * 0.45, -hw + 2.5, v.length * 0.56, v.width - 5);
        // Roof panel
        ctx.fillStyle = v.kind === 'police' ? '#1e3a8a' : v.color;
        ctx.fillRect(-hl * 0.3, -hw + 3.5, v.length * 0.32, v.width - 7);

        // Iconic Checker Taxi side stripe & glowing roof TAXI sign
        if (v.isPlayerTaxi || v.kind === 'taxi') {
          ctx.fillStyle = '#111827';
          for (let sx = -hl + 8; sx < hl - 10; sx += 6) {
            ctx.fillRect(sx, -hw, 3, 2);
            ctx.fillRect(sx, hw - 2, 3, 2);
          }
          // Roof sign glows amber when available!
          const signLit = v.isPlayerTaxi ? v.passengerCount === 0 : true;
          ctx.fillStyle = signLit ? '#fef08a' : '#334155';
          ctx.fillRect(-3.5, -5.5, 7, 11);
        }

        // Ambulance cross
        if (v.kind === 'ambulance') {
          ctx.fillStyle = '#dc2626';
          ctx.fillRect(-10, -2, 12, 4);
          ctx.fillRect(-6, -6, 4, 12);
        }

        // Emergency lightbar flashing
        if (v.sirenActive || v.kind === 'police') {
          const flash = Math.sin(simTime * 16 + v.sirenPhase) > 0;
          ctx.fillStyle = flash ? '#ef4444' : '#3b82f6';
          ctx.fillRect(1, -hw + 3, 4, 7);
          ctx.fillStyle = flash ? '#3b82f6' : '#ef4444';
          ctx.fillRect(1, hw - 10, 4, 7);
          if (v.sirenActive) {
            ctx.fillStyle = flash ? 'rgba(239,68,68,0.25)' : 'rgba(59,130,246,0.25)';
            ctx.beginPath();
            ctx.arc(3, 0, 32, 0, Math.PI * 2);
            ctx.fill();
          }
        }
      }

      // Headlights
      ctx.fillStyle = lighting.headlightsOn ? '#fef9c3' : '#e2e8f0';
      ctx.fillRect(hl - 2, -hw + 2.5, 2.5, 4);
      ctx.fillRect(hl - 2, hw - 6.5, 2.5, 4);

      // Taillights / Brake lights
      ctx.fillStyle = v.braking ? '#ff2a2a' : '#881313';
      ctx.fillRect(-hl, -hw + 2.5, 2.5, 4.5);
      ctx.fillRect(-hl, hw - 7, 2.5, 4.5);

      // Blinkers / Hazards
      const blinkOn = Math.floor(v.blinkerTimer * 3.8) % 2 === 0;
      if (blinkOn && v.blinker !== 'none') {
        ctx.fillStyle = '#fbbf24';
        if (v.blinker === 'left' || v.blinker === 'hazard') {
          ctx.fillRect(hl - 3, -hw + 0.5, 3, 2.5);
          ctx.fillRect(-hl, -hw + 0.5, 3, 2.5);
        }
        if (v.blinker === 'right' || v.blinker === 'hazard') {
          ctx.fillRect(hl - 3, hw - 3, 3, 2.5);
          ctx.fillRect(-hl, hw - 3, 3, 2.5);
        }
      }

      ctx.restore();
    }
  }

  private drawPedestrians(
    ctx: CanvasRenderingContext2D,
    pedestrians: Pedestrian[],
    minX: number,
    maxX: number,
    minY: number,
    maxY: number,
    lighting: LightingPalette,
  ): void {
    for (let i = 0; i < pedestrians.length; i++) {
      const p = pedestrians[i];
      if (!p.active) continue;
      if (p.x < minX - 24 || p.x > maxX + 24 || p.y < minY - 24 || p.y > maxY + 24) continue;

      // Ground shadow
      ctx.fillStyle = `rgba(0,0,0,${lighting.shadowAlpha * 0.9})`;
      ctx.beginPath();
      ctx.ellipse(p.x + 2, p.y + 3, 4.5, 3.2, 0, 0, Math.PI * 2);
      ctx.fill();

      if (p.umbrellaColor) {
        // Colorful open umbrella in rain!
        ctx.fillStyle = p.umbrellaColor;
        ctx.beginPath();
        ctx.arc(p.x, p.y, 7.5, 0, Math.PI * 2);
        ctx.fill();
        ctx.strokeStyle = 'rgba(0,0,0,0.28)';
        ctx.lineWidth = 1;
        ctx.stroke();
        ctx.fillStyle = '#fff';
        ctx.beginPath();
        ctx.arc(p.x, p.y, 1.3, 0, Math.PI * 2);
        ctx.fill();
      } else {
        ctx.save();
        ctx.translate(p.x, p.y);
        ctx.rotate(p.heading);
        const swing = Math.sin(p.walkCycle) * 1.8;
        // Shoulders/torso
        ctx.fillStyle = p.shirtColor;
        ctx.beginPath();
        ctx.ellipse(0, 0, 3.5, 5.2 + swing * 0.15, 0, 0, Math.PI * 2);
        ctx.fill();
        // Head
        ctx.fillStyle = p.hairColor;
        ctx.beginPath();
        ctx.arc(0.5, 0, 2.8, 0, Math.PI * 2);
        ctx.fill();
        // Bag
        if (p.hasBag) {
          ctx.fillStyle = '#78350f';
          ctx.fillRect(-1.5, 4.8, 3.5, 2.5);
        }
        ctx.restore();
      }

      // Highlight waiting passenger waving for taxi!
      if (p.state === 'hailing_taxi') {
        ctx.strokeStyle = '#38bdf8';
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.arc(p.x, p.y, 10, 0, Math.PI * 2);
        ctx.stroke();
      }
    }
  }

  private drawParticles(
    ctx: CanvasRenderingContext2D,
    particles: Particle[],
    minX: number,
    maxX: number,
    minY: number,
    maxY: number,
  ): void {
    for (let i = 0; i < particles.length; i++) {
      const pt = particles[i];
      if (!pt.active) continue;
      if (pt.x < minX || pt.x > maxX || pt.y < minY || pt.y > maxY) continue;
      const ratio = pt.life / pt.maxLife;
      ctx.globalAlpha = ratio * 0.65;
      ctx.fillStyle = pt.color;
      ctx.beginPath();
      ctx.arc(pt.x, pt.y, pt.size * (pt.kind === 'smoke' ? 1.8 - ratio * 0.8 : 1), 0, Math.PI * 2);
      ctx.fill();
    }
    ctx.globalAlpha = 1;
  }

  private drawBuildings(
    ctx: CanvasRenderingContext2D,
    buildings: Building[],
    cam: CameraState,
    minX: number,
    maxX: number,
    minY: number,
    maxY: number,
    lighting: LightingPalette,
  ): void {
    // Subtle 2.5D top-down parallax factor (classic GTA 2 / Chinatown Wars depth!)
    const parallaxScale = 0.0011 * cam.tilt;

    for (let i = 0; i < buildings.length; i++) {
      const b = buildings[i];
      if (b.x + b.w < minX - 100 || b.x > maxX + 100 || b.y + b.h < minY - 100 || b.y > maxY + 100) continue;

      // Cast building shadow
      ctx.fillStyle = `rgba(10, 14, 22, ${lighting.shadowAlpha})`;
      ctx.fillRect(
        b.x + lighting.shadowOffsetX * (b.height / 32),
        b.y + lighting.shadowOffsetY * (b.height / 32),
        b.w,
        b.h,
      );

      // Compute extruded rooftop offset away from camera center
      const bcx = b.x + b.w * 0.5;
      const bcy = b.y + b.h * 0.5;
      const offX = Math.max(-28, Math.min(28, (bcx - cam.x) * b.height * parallaxScale));
      const offY = Math.max(-28, Math.min(28, (bcy - cam.y) * b.height * parallaxScale)) - b.height * 0.12;

      const rx = b.x + offX;
      const ry = b.y + offY;

      if (b.style === 'silo') {
        ctx.fillStyle = b.facadeColor;
        ctx.beginPath();
        ctx.arc(bcx, bcy, b.w * 0.45, 0, Math.PI * 2);
        ctx.fill();
        ctx.fillStyle = b.roofColor;
        ctx.beginPath();
        ctx.arc(bcx + offX * 0.5, bcy + offY * 0.5, b.w * 0.42, 0, Math.PI * 2);
        ctx.fill();
        continue;
      }

      // Visible extruded side facades
      ctx.fillStyle = b.facadeColor;
      ctx.beginPath();
      // Bottom facade
      ctx.moveTo(b.x, b.y + b.h);
      ctx.lineTo(b.x + b.w, b.y + b.h);
      ctx.lineTo(rx + b.w, ry + b.h);
      ctx.lineTo(rx, ry + b.h);
      ctx.closePath();
      ctx.fill();

      // Side facades
      ctx.fillStyle = 'rgba(0,0,0,0.16)';
      ctx.fill();
      ctx.fillStyle = b.facadeColor;
      if (offX < 0) {
        ctx.beginPath();
        ctx.moveTo(b.x + b.w, b.y);
        ctx.lineTo(b.x + b.w, b.y + b.h);
        ctx.lineTo(rx + b.w, ry + b.h);
        ctx.lineTo(rx + b.w, ry);
        ctx.closePath();
        ctx.fill();
      } else {
        ctx.beginPath();
        ctx.moveTo(b.x, b.y);
        ctx.lineTo(b.x, b.y + b.h);
        ctx.lineTo(rx, ry + b.h);
        ctx.lineTo(rx, ry);
        ctx.closePath();
        ctx.fill();
      }

      // Lit evening windows on bottom facade strip
      if (b.windowCols > 0 && ry + b.h < b.y + b.h - 4) {
        const winY = ry + b.h + 4;
        const winH = Math.min(6, (b.y + b.h - (ry + b.h)) * 0.42);
        const stepX = b.w / (b.windowCols + 1);
        for (let c = 1; c <= b.windowCols; c++) {
          const lit = ((b.windowSeed + c * 17) % 100) / 100 < lighting.windowsLitRatio;
          ctx.fillStyle = lit ? '#ffd98a' : 'rgba(18, 28, 42, 0.55)';
          ctx.fillRect(rx + c * stepX - 4, winY, 8, winH);
        }
      }

      // Rooftop main face
      ctx.fillStyle = b.roofColor;
      ctx.fillRect(rx, ry, b.w, b.h);
      ctx.strokeStyle = b.trimColor;
      ctx.lineWidth = 3;
      ctx.strokeRect(rx + 1.5, ry + 1.5, b.w - 3, b.h - 3);

      // Rooftop architectural details
      if (b.hasSkylight) {
        ctx.fillStyle = 'rgba(120, 195, 235, 0.35)';
        ctx.fillRect(rx + b.w * 0.25, ry + b.h * 0.25, b.w * 0.5, b.h * 0.5);
        ctx.strokeStyle = 'rgba(255,255,255,0.22)';
        ctx.lineWidth = 1.5;
        ctx.strokeRect(rx + b.w * 0.25, ry + b.h * 0.25, b.w * 0.5, b.h * 0.5);
      }

      if (b.hasACUnits) {
        ctx.fillStyle = 'rgba(0,0,0,0.22)';
        ctx.fillRect(rx + 12, ry + 12, 16, 12);
        ctx.fillStyle = '#9aa3ad';
        ctx.fillRect(rx + 10, ry + 10, 16, 12);
      }

      if (b.hasHelipad) {
        const hx = rx + b.w * 0.5;
        const hy = ry + b.h * 0.5;
        ctx.strokeStyle = '#dc2626';
        ctx.lineWidth = 4;
        ctx.beginPath();
        ctx.arc(hx, hy, 26, 0, Math.PI * 2);
        ctx.stroke();
        ctx.fillStyle = '#dc2626';
        ctx.font = 'bold 26px "Barlow Condensed", sans-serif';
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.fillText('H', hx, hy + 1);
      }

      // Roof / Street Signage (glowing gently at dusk/night!)
      if (b.signText && cam.zoom > 0.52) {
        ctx.save();
        ctx.font = '700 13px "Barlow Condensed", sans-serif';
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        if (lighting.lampsOn && b.district === 'nightlife') {
          ctx.shadowColor = b.signColor ?? '#f59e0b';
          ctx.shadowBlur = 12;
        }
        ctx.fillStyle = b.signColor ?? '#f8fafc';
        ctx.fillText(b.signText, rx + b.w * 0.5, ry + b.h - 14);
        ctx.restore();
      }
    }
  }

  private drawCanopyProps(
    ctx: CanvasRenderingContext2D,
    props: PropObject[],
    minX: number,
    maxX: number,
    minY: number,
    maxY: number,
    lighting: LightingPalette,
  ): void {
    for (let i = 0; i < props.length; i++) {
      const p = props[i];
      if (p.kind !== 'tree') continue;
      if (p.x < minX - 40 || p.x > maxX + 40 || p.y < minY - 40 || p.y > maxY + 40) continue;

      ctx.fillStyle = `rgba(0,0,0,${lighting.shadowAlpha})`;
      ctx.beginPath();
      ctx.arc(p.x + lighting.shadowOffsetX * 0.4, p.y + lighting.shadowOffsetY * 0.4, p.radius, 0, Math.PI * 2);
      ctx.fill();

      ctx.fillStyle = '#2d4c2b';
      ctx.beginPath();
      ctx.arc(p.x, p.y, p.radius, 0, Math.PI * 2);
      ctx.fill();

      ctx.fillStyle = '#48703c';
      ctx.beginPath();
      ctx.arc(p.x - p.radius * 0.2, p.y - p.radius * 0.2, p.radius * 0.68, 0, Math.PI * 2);
      ctx.fill();
    }
  }

  private drawTrafficLights(
    ctx: CanvasRenderingContext2D,
    city: CityData,
    minX: number,
    maxX: number,
    minY: number,
    maxY: number,
    lighting: LightingPalette,
  ): void {
    for (const node of city.network.nodeList) {
      if (!node.hasTrafficLight) continue;
      if (node.x < minX - 80 || node.x > maxX + 80 || node.y < minY - 80 || node.y > maxY + 80) continue;

      const phase = node.lightPhase ?? 0;
      const nsColor = phase === 0 ? '#22c55e' : phase === 1 ? '#facc15' : '#ef4444';
      const ewColor = phase === 2 ? '#22c55e' : phase === 3 ? '#facc15' : '#ef4444';

      // Corner signal indicators (crisp and legible from top-down!)
      const spots = [
        [node.x - 42, node.y - 42, ewColor],
        [node.x + 42, node.y + 42, ewColor],
        [node.x + 42, node.y - 42, nsColor],
        [node.x - 42, node.y + 42, nsColor],
      ] as const;

      for (const [sx, sy, col] of spots) {
        if (lighting.lampsOn) {
          ctx.fillStyle = col === '#22c55e' ? 'rgba(34,197,94,0.22)' : col === '#facc15' ? 'rgba(250,204,21,0.22)' : 'rgba(239,68,68,0.22)';
          ctx.beginPath();
          ctx.arc(sx, sy, 12, 0, Math.PI * 2);
          ctx.fill();
        }
        ctx.fillStyle = '#0f172a';
        ctx.beginPath();
        ctx.arc(sx, sy, 5, 0, Math.PI * 2);
        ctx.fill();
        ctx.fillStyle = col;
        ctx.beginPath();
        ctx.arc(sx, sy, 3.2, 0, Math.PI * 2);
        ctx.fill();
      }
    }
  }

  private drawStreetlampGlows(
    ctx: CanvasRenderingContext2D,
    props: PropObject[],
    minX: number,
    maxX: number,
    minY: number,
    maxY: number,
    lampIntensity: number,
  ): void {
    const a = lampIntensity * 0.24;
    for (let i = 0; i < props.length; i++) {
      const p = props[i];
      if (p.kind !== 'lamp') continue;
      if (p.x < minX - 70 || p.x > maxX + 70 || p.y < minY - 70 || p.y > maxY + 70) continue;
      const g = ctx.createRadialGradient(p.x, p.y, 2, p.x, p.y, 64);
      g.addColorStop(0, `rgba(255, 206, 125, ${a})`);
      g.addColorStop(1, 'rgba(255, 206, 125, 0)');
      ctx.fillStyle = g;
      ctx.beginPath();
      ctx.arc(p.x, p.y, 64, 0, Math.PI * 2);
      ctx.fill();

      ctx.fillStyle = '#fef3c7';
      ctx.beginPath();
      ctx.arc(p.x, p.y, 2.5, 0, Math.PI * 2);
      ctx.fill();
    }
  }
}
