import {
  Building,
  DistrictDef,
  DistrictId,
  PointOfInterest,
  PropObject,
  RiverBridge,
  RoundaboutDef,
} from './types';
import { RoadNetwork } from './RoadNetwork';

export const WORLD_WIDTH = 3600;
export const WORLD_HEIGHT = 2560;
export const RIVER_X_START = 2165;
export const RIVER_X_END = 2355;

export const COL_X = [240, 680, 1120, 1580, 2020, 2500, 2940, 3360];
export const ROW_Y = [220, 620, 1040, 1460, 1900, 2340];

export const ROUNDABOUT: RoundaboutDef = {
  cx: COL_X[2], // 1120
  cy: ROW_Y[3], // 1460
  radius: 112,
  roadWidth: 66,
};

export const DISTRICTS: DistrictDef[] = [
  {
    id: 'industrial',
    name: 'Промзона',
    bounds: { x: 0, y: 0, w: 900, h: 1250 },
    baseTrafficMult: 0.72,
    pedMult: 0.35,
    accentColor: '#d97706',
    roofPalette: ['#525861', '#605a52', '#4c525a', '#686e75'],
    facadePalette: ['#6c7278', '#7d776f', '#5e666e'],
  },
  {
    id: 'residential',
    name: 'Жилой квартал',
    bounds: { x: 0, y: 1250, w: 900, h: 1310 },
    baseTrafficMult: 0.65,
    pedMult: 0.75,
    accentColor: '#65a30d',
    roofPalette: ['#6b5c52', '#75665a', '#5f6870', '#877667'],
    facadePalette: ['#b8aa98', '#c7baa8', '#a3998b', '#9d9fa3'],
  },
  {
    id: 'business',
    name: 'Деловой район',
    bounds: { x: 900, y: 0, w: 1265, h: 830 },
    baseTrafficMult: 1.15,
    pedMult: 1.05,
    accentColor: '#38bdf8',
    roofPalette: ['#424f5e', '#384654', '#4a5a68', '#536270'],
    facadePalette: ['#4b657d', '#5c768e', '#3f566b', '#6d7f8e'],
  },
  {
    id: 'downtown',
    name: 'Центр',
    bounds: { x: 900, y: 830, w: 1265, h: 1120 },
    baseTrafficMult: 1.35,
    pedMult: 1.3,
    accentColor: '#f59e0b',
    roofPalette: ['#54504e', '#4c545e', '#635c56', '#585f66'],
    facadePalette: ['#968f84', '#7f8994', '#a89a87', '#6c7580'],
  },
  {
    id: 'oldtown',
    name: 'Старый город',
    bounds: { x: 2355, y: 0, w: 1245, h: 1680 },
    baseTrafficMult: 0.68,
    pedMult: 0.95,
    accentColor: '#ea580c',
    roofPalette: ['#8f4d3b', '#9e5942', '#7c4e40', '#856046'],
    facadePalette: ['#d1be9f', '#c7ad8d', '#bfa588', '#d6c6ab'],
  },
  {
    id: 'nightlife',
    name: 'Квартал огней',
    bounds: { x: 900, y: 1950, w: 2700, h: 610 },
    baseTrafficMult: 1.1,
    pedMult: 1.25,
    accentColor: '#e11d48',
    roofPalette: ['#3d3c47', '#4a414c', '#3c4552', '#4c4654'],
    facadePalette: ['#524d5c', '#5e505e', '#46515e'],
  },
];

export interface CityData {
  network: RoadNetwork;
  buildings: Building[];
  props: PropObject[];
  pois: PointOfInterest[];
  bridges: RiverBridge[];
  parks: Array<{ x: number; y: number; w: number; h: number; isPlaza?: boolean; name: string }>;
  parkingLots: Array<{ x: number; y: number; w: number; h: number }>;
  sidewalkPolys: Array<{ x: number; y: number; w: number; h: number; isCobble?: boolean }>;
  districts: DistrictDef[];
}

export function getDistrictAt(x: number, y: number): DistrictDef {
  // Prioritize nightlife for east-south blocks as well
  if (x >= RIVER_X_END && y >= 1680) return DISTRICTS[5];
  for (const d of DISTRICTS) {
    if (x >= d.bounds.x && x < d.bounds.x + d.bounds.w && y >= d.bounds.y && y < d.bounds.y + d.bounds.h) {
      return d;
    }
  }
  return DISTRICTS[3];
}

function makeRng(seed: number): () => number {
  let s = seed >>> 0;
  return () => {
    s = (s * 1664525 + 1013904223) >>> 0;
    return s / 4294967296;
  };
}

export class CityGenerator {
  public generate(seed = 2006): CityData {
    const rand = makeRng(seed);
    const network = new RoadNetwork();
    const buildings: Building[] = [];
    const props: PropObject[] = [];
    const pois: PointOfInterest[] = [];
    const parks: CityData['parks'] = [];
    const parkingLots: CityData['parkingLots'] = [];
    const sidewalkPolys: CityData['sidewalkPolys'] = [];

    const bridges: RiverBridge[] = [
      { y: ROW_Y[1], xStart: RIVER_X_START - 24, xEnd: RIVER_X_END + 24, width: 78 },
      { y: ROW_Y[3], xStart: RIVER_X_START - 24, xEnd: RIVER_X_END + 24, width: 88 },
      { y: ROW_Y[4], xStart: RIVER_X_START - 24, xEnd: RIVER_X_END + 24, width: 76 },
    ];

    const nid = (c: number, r: number) => `n_${c}_${r}`;

    // 1. Add grid nodes (skipping c=2, r=3 which becomes the roundabout!)
    for (let c = 0; c < COL_X.length; c++) {
      for (let r = 0; r < ROW_Y.length; r++) {
        if (c === 2 && r === 3) continue;
        const x = COL_X[c];
        const y = ROW_Y[r];
        const district = getDistrictAt(x, y).id;
        const isBorder = c === 0 || c === COL_X.length - 1 || r === 0 || r === ROW_Y.length - 1;
        const hasTrafficLight =
          !isBorder &&
          (c === 1 || c === 2 || c === 3 || c === 4 || c === 5 || c === 6) &&
          !(c === 6 && r === 2);
        network.addNode({
          id: nid(c, r),
          x,
          y,
          hasTrafficLight,
          isRoundabout: false,
          phaseOffset: ((c * 3 + r * 5) % 4) * 5.2,
          district,
        });
      }
    }

    // 2. Add Roundabout 8-node counter-clockwise ring (right-hand drive!)
    const rbNodes: string[] = [];
    const rbAngles = [
      { id: 'rb_E', a: 0 },
      { id: 'rb_NE', a: -Math.PI / 4 },
      { id: 'rb_N', a: -Math.PI / 2 },
      { id: 'rb_NW', a: (-3 * Math.PI) / 4 },
      { id: 'rb_W', a: Math.PI },
      { id: 'rb_SW', a: (3 * Math.PI) / 4 },
      { id: 'rb_S', a: Math.PI / 2 },
      { id: 'rb_SE', a: Math.PI / 4 },
    ];
    for (const item of rbAngles) {
      network.addNode({
        id: item.id,
        x: ROUNDABOUT.cx + Math.cos(item.a) * ROUNDABOUT.radius,
        y: ROUNDABOUT.cy + Math.sin(item.a) * ROUNDABOUT.radius,
        hasTrafficLight: false,
        isRoundabout: true,
        phaseOffset: 0,
        district: 'downtown',
      });
      rbNodes.push(item.id);
    }

    // Connect roundabout loop CCW: E -> NE -> N -> NW -> W -> SW -> S -> SE -> E
    for (let i = 0; i < rbNodes.length; i++) {
      const from = rbNodes[i];
      const to = rbNodes[(i + 1) % rbNodes.length];
      network.addDirectedEdge({
        id: `${from}->${to}`,
        from,
        to,
        roadWidth: ROUNDABOUT.roadWidth,
        lanes: 1,
        oneWay: true,
        surface: 'asphalt',
        speedLimit: 120,
        district: 'downtown',
        isRoundabout: true,
        laneOffset: 0,
      });
    }

    // 3. Connect horizontal roads
    for (let r = 0; r < ROW_Y.length; r++) {
      for (let c = 0; c < COL_X.length - 1; c++) {
        // River crossing only at bridge rows (1, 3, 4)
        if (c === 4 && r !== 1 && r !== 3 && r !== 4) continue;
        const isBridge = c === 4;
        const y = ROW_Y[r];
        const midX = (COL_X[c] + COL_X[c + 1]) / 2;
        const district = getDistrictAt(midX, y).id;

        // Roundabout connection on Row 3
        if (r === 3 && c === 1) {
          network.addRoadSegment({
            a: nid(1, 3),
            b: 'rb_W',
            roadWidth: 80,
            surface: 'asphalt',
            speedLimit: 165,
            district: 'downtown',
            hasCrosswalk: true,
          });
          continue;
        }
        if (r === 3 && c === 2) {
          network.addRoadSegment({
            a: 'rb_E',
            b: nid(3, 3),
            roadWidth: 84,
            surface: 'asphalt',
            speedLimit: 175,
            district: 'downtown',
            hasCrosswalk: true,
          });
          continue;
        }

        const isOldTownNarrow = c >= 5 && r === 2;
        const roadWidth = isBridge
          ? r === 3
            ? 88
            : 76
          : isOldTownNarrow
            ? 48
            : r === 3 || r === 1
              ? 82
              : 68;
        const surface = isBridge ? 'bridge' : c >= 5 && r <= 3 ? 'cobble' : 'asphalt';
        const speedLimit = isOldTownNarrow ? 115 : district === 'oldtown' ? 130 : r === 3 ? 185 : 165;

        network.addRoadSegment({
          a: nid(c, r),
          b: nid(c + 1, r),
          roadWidth,
          oneWay: isOldTownNarrow, // Scenic narrow one-way street eastbound in Old Town!
          surface,
          speedLimit,
          district,
          isBridge,
          hasCrosswalk: !isBridge,
        });
      }
    }

    // 4. Connect vertical roads
    for (let c = 0; c < COL_X.length; c++) {
      for (let r = 0; r < ROW_Y.length - 1; r++) {
        // Roundabout connection on Col 2
        if (c === 2 && r === 2) {
          network.addRoadSegment({
            a: nid(2, 2),
            b: 'rb_N',
            roadWidth: 82,
            surface: 'asphalt',
            speedLimit: 175,
            district: 'downtown',
            hasCrosswalk: true,
          });
          continue;
        }
        if (c === 2 && r === 3) {
          network.addRoadSegment({
            a: 'rb_S',
            b: nid(2, 4),
            roadWidth: 82,
            surface: 'asphalt',
            speedLimit: 175,
            district: 'downtown',
            hasCrosswalk: true,
          });
          continue;
        }

        const x = COL_X[c];
        const midY = (ROW_Y[r] + ROW_Y[r + 1]) / 2;
        const district = getDistrictAt(x, midY).id;

        const isOldTownOneWay = c === 6 && r < 2; // One-way southbound in Old Town
        const roadWidth = isOldTownOneWay ? 48 : c === 3 || c === 2 ? 82 : 68;
        const surface = c >= 5 && r <= 2 ? 'cobble' : 'asphalt';
        const speedLimit = isOldTownOneWay ? 115 : district === 'oldtown' ? 130 : c === 3 ? 185 : 165;

        network.addRoadSegment({
          a: nid(c, r),
          b: nid(c, r + 1),
          roadWidth,
          oneWay: isOldTownOneWay,
          surface,
          speedLimit,
          district,
          hasCrosswalk: true,
        });
      }
    }

    network.buildCrosswalks();

    // 5. Generate City Blocks: sidewalks, buildings, landmarks, parks, POIs
    let bCounter = 0;
    let pCounter = 0;

    const addPOI = (
      name: string,
      kind: PointOfInterest['kind'],
      district: DistrictId,
      bx: number,
      by: number,
      nodeId: string,
      curbX: number,
      curbY: number,
      heading: number,
      color: string,
    ) => {
      pois.push({
        id: `poi_${pCounter++}`,
        name,
        kind,
        district,
        x: bx,
        y: by,
        nodeId,
        curbX,
        curbY,
        heading,
        color,
      });
    };

    const streetSigns = {
      downtown: ['КАФЕ', 'КИНО', 'БАНК', 'ЦУМ', 'ОТЕЛЬ', 'БУТИК'],
      business: ['PLAZA', 'TOWER', 'BANK', 'METRO', 'OFFICE'],
      nightlife: ['CLUB', 'BAR 24', 'NEON', 'LOUNGE', 'DINER', 'JAZZ'],
      oldtown: ['ПЕКАРНЯ', 'КНИГИ', 'ЛАВКА', 'БИСТРО', 'ГАЛЕРЕЯ'],
      residential: ['ПРОДУКТЫ', 'АПТЕКА', 'ЦВЕТЫ', 'ПОЧТА'],
      industrial: ['СКЛАД', 'АВТОСЕРВИС', 'ДЕПО', 'ЦЕХ 4'],
    };

    for (let c = 0; c < COL_X.length - 1; c++) {
      // Skip the river column (between c=4 and c=5)
      if (c === 4) continue;
      for (let r = 0; r < ROW_Y.length - 1; r++) {
        const roadPadL = c === 2 || c === 3 ? 41 : 34;
        const roadPadR = c + 1 === 2 || c + 1 === 3 ? 41 : 34;
        const roadPadT = r === 1 || r === 3 ? 41 : 34;
        const roadPadB = r + 1 === 1 || r + 1 === 3 ? 41 : 34;

        const bx = COL_X[c] + roadPadL;
        const by = ROW_Y[r] + roadPadT;
        const bw = COL_X[c + 1] - roadPadR - bx;
        const bh = ROW_Y[r + 1] - roadPadB - by;
        const cx = bx + bw / 2;
        const cy = by + bh / 2;
        const districtDef = getDistrictAt(cx, cy);
        const district = districtDef.id;

        // Avoid blocking roundabout corners
        const isRoundaboutAdj =
          (c === 1 && r === 2) || (c === 2 && r === 2) || (c === 1 && r === 3) || (c === 2 && r === 3);

        sidewalkPolys.push({
          x: bx,
          y: by,
          w: bw,
          h: bh,
          isCobble: c >= 5 && r <= 2,
        });

        // Corner streetlamps
        const lampInset = 8;
        const corners = [
          [bx + lampInset, by + lampInset],
          [bx + bw - lampInset, by + lampInset],
          [bx + lampInset, by + bh - lampInset],
          [bx + bw - lampInset, by + bh - lampInset],
        ];
        for (const [lx, ly] of corners) {
          if (isRoundaboutAdj && Math.hypot(lx - ROUNDABOUT.cx, ly - ROUNDABOUT.cy) < ROUNDABOUT.radius + 36) {
            continue;
          }
          props.push({ kind: 'lamp', x: lx, y: ly, radius: 4, angle: 0 });
        }

        // Special Landmark Blocks!
        // Railway Station (Вокзал) at (c=3, r=0)
        if (c === 3 && r === 0) {
          buildings.push({
            id: `b_${bCounter++}`,
            x: bx + 28,
            y: by + 28,
            w: bw - 56,
            h: bh * 0.56,
            height: 44,
            district: 'business',
            roofColor: '#485966',
            facadeColor: '#b0a695',
            trimColor: '#756f64',
            style: 'station',
            windowRows: 2,
            windowCols: 10,
            windowSeed: 42,
            signText: 'ВОКЗАЛ',
            signColor: '#f59e0b',
            hasSkylight: true,
          });
          // Plaza in front of station
          parks.push({ x: bx + 28, y: by + bh * 0.62, w: bw - 56, h: bh * 0.3, isPlaza: true, name: 'Вокзальная площадь' });
          props.push({ kind: 'bus_shelter', x: bx + 78, y: by + bh - 12, radius: 18, angle: 0 });
          addPOI('Ж/Д Вокзал', 'station', 'business', cx, by + bh - 26, nid(3, 1), cx, by + bh + 18, 0, '#f59e0b');
          addPOI('Остановка Вокзал', 'bus_stop', 'business', bx + 78, by + bh - 12, nid(3, 1), bx + 78, by + bh + 18, 0, '#38bdf8');
          continue;
        }

        // Hospital (Больница) at (c=4-1? -> c=3, r=1)
        if (c === 2 && r === 0) {
          buildings.push({
            id: `b_${bCounter++}`,
            x: bx + 32,
            y: by + 28,
            w: bw - 64,
            h: bh - 92,
            height: 58,
            district: 'business',
            roofColor: '#d0d5da',
            facadeColor: '#e2e5e8',
            trimColor: '#dc2626',
            style: 'hospital',
            windowRows: 4,
            windowCols: 8,
            windowSeed: 99,
            signText: 'БОЛЬНИЦА',
            signColor: '#ef4444',
            hasHelipad: true,
          });
          props.push({ kind: 'parked_car', x: bx + 62, y: by + bh - 34, radius: 14, angle: Math.PI / 2, color: '#f8fafc', secondaryColor: '#dc2626' });
          addPOI('Центральная больница', 'hospital', 'business', cx, by + bh - 20, nid(2, 1), cx, by + bh + 18, 0, '#ef4444');
          continue;
        }

        // Gas Station (АЗС) at (c=0, r=1) Industrial west
        if (c === 0 && r === 1) {
          buildings.push({
            id: `b_${bCounter++}`,
            x: bx + 24,
            y: by + 26,
            w: bw * 0.42,
            h: bh * 0.36,
            height: 22,
            district: 'industrial',
            roofColor: '#56606b',
            facadeColor: '#d1d5db',
            trimColor: '#f59e0b',
            style: 'warehouse',
            windowRows: 1,
            windowCols: 4,
            windowSeed: 12,
            signText: 'МАРКЕТ',
            signColor: '#f59e0b',
          });
          buildings.push({
            id: `b_${bCounter++}`,
            x: bx + 54,
            y: by + bh * 0.56,
            w: bw - 108,
            h: 64,
            height: 28,
            district: 'industrial',
            roofColor: '#d97706',
            facadeColor: '#e5e7eb',
            trimColor: '#1f2937',
            style: 'gas_canopy',
            windowRows: 0,
            windowCols: 0,
            windowSeed: 1,
            signText: 'АЗС',
            signColor: '#fbbf24',
          });
          for (let p = 0; p < 3; p++) {
            props.push({ kind: 'pump', x: bx + 92 + p * 68, y: by + bh * 0.56 + 32, radius: 7, angle: 0 });
          }
          addPOI('АЗС Север', 'gas_station', 'industrial', cx, by + bh - 18, nid(1, 2), cx, by + bh + 18, 0, '#f59e0b');
          continue;
        }

        // Second Gas Station + Service Bay (СТО) at (c=5, r=4)
        if (c === 5 && r === 4) {
          buildings.push({
            id: `b_${bCounter++}`,
            x: bx + 28,
            y: by + 30,
            w: bw * 0.46,
            h: bh * 0.42,
            height: 26,
            district: 'nightlife',
            roofColor: '#485460',
            facadeColor: '#9aa5b1',
            trimColor: '#38bdf8',
            style: 'service_bay',
            windowRows: 1,
            windowCols: 3,
            windowSeed: 77,
            signText: 'СТО 24',
            signColor: '#38bdf8',
          });
          buildings.push({
            id: `b_${bCounter++}`,
            x: bx + bw * 0.56,
            y: by + bh * 0.52,
            w: bw * 0.36,
            h: 64,
            height: 26,
            district: 'nightlife',
            roofColor: '#0284c7',
            facadeColor: '#e2e8f0',
            trimColor: '#0f172a',
            style: 'gas_canopy',
            windowRows: 0,
            windowCols: 0,
            windowSeed: 2,
            signText: 'АЗС',
            signColor: '#38bdf8',
          });
          addPOI('Автосервис (СТО)', 'service_station', 'nightlife', bx + 92, by + 16, nid(5, 4), bx + 92, by - 18, Math.PI, '#38bdf8');
          addPOI('АЗС Набережная', 'gas_station', 'nightlife', bx + bw - 82, by + bh - 16, nid(6, 5), bx + bw - 82, by + bh + 18, 0, '#0ea5e9');
          continue;
        }

        // Shopping Mall (ТРЦ) at (c=3, r=2)
        if (c === 3 && r === 2) {
          buildings.push({
            id: `b_${bCounter++}`,
            x: bx + 26,
            y: by + 26,
            w: bw - 52,
            h: bh - 92,
            height: 48,
            district: 'downtown',
            roofColor: '#5c6570',
            facadeColor: '#c4bcae',
            trimColor: '#f59e0b',
            style: 'mall',
            windowRows: 3,
            windowCols: 9,
            windowSeed: 31,
            signText: 'ЦЕНТР МОЛЛ',
            signColor: '#fbbf24',
            hasSkylight: true,
            hasACUnits: true,
          });
          parkingLots.push({ x: bx + 26, y: by + bh - 56, w: bw - 52, h: 40 });
          for (let i = 0; i < 6; i++) {
            if (rand() > 0.25) {
              props.push({
                kind: 'parked_car',
                x: bx + 54 + i * 48,
                y: by + bh - 36,
                radius: 13,
                angle: Math.PI / 2,
                color: ['#b91c1c', '#334155', '#e2e8f0', '#2563eb', '#ca8a04', '#4b5563'][i],
              });
            }
          }
          addPOI('ТРЦ Центр Молл', 'mall', 'downtown', cx, by + bh - 18, nid(3, 3), cx, by + bh + 18, 0, '#fbbf24');
          continue;
        }

        // Central City Park (c=1, r=1)
        if (c === 1 && r === 1) {
          parks.push({ x: bx + 18, y: by + 18, w: bw - 36, h: bh - 36, name: 'Городской парк' });
          props.push({ kind: 'fountain', x: cx, y: cy, radius: 34, angle: 0 });
          for (let i = 0; i < 14; i++) {
            const tx = bx + 42 + rand() * (bw - 84);
            const ty = by + 42 + rand() * (bh - 84);
            if (Math.hypot(tx - cx, ty - cy) > 68) {
              props.push({ kind: 'tree', x: tx, y: ty, radius: 18 + rand() * 11, angle: rand() * Math.PI * 2 });
            }
          }
          props.push({ kind: 'bench', x: cx - 54, y: cy, radius: 10, angle: Math.PI / 2 });
          props.push({ kind: 'bench', x: cx + 54, y: cy, radius: 10, angle: Math.PI / 2 });
          addPOI('Городской парк', 'park', 'industrial', cx, by + bh - 16, nid(1, 2), cx, by + bh + 18, 0, '#22c55e');
          continue;
        }

        // Residential Courtyard Park (c=1, r=4)
        if (c === 1 && r === 4) {
          parks.push({ x: bx + 20, y: by + 20, w: bw - 40, h: bh - 40, name: 'Южный сквер' });
          props.push({ kind: 'statue', x: cx, y: cy, radius: 16, angle: 0 });
          for (let i = 0; i < 12; i++) {
            const tx = bx + 38 + rand() * (bw - 76);
            const ty = by + 38 + rand() * (bh - 76);
            if (Math.hypot(tx - cx, ty - cy) > 48) {
              props.push({ kind: 'tree', x: tx, y: ty, radius: 16 + rand() * 10, angle: 0 });
            }
          }
          addPOI('Южный сквер', 'park', 'residential', cx, by + 18, nid(1, 4), cx, by - 18, Math.PI, '#4ade80');
          continue;
        }

        // Old Town Plaza (c=6, r=1)
        if (c === 6 && r === 1) {
          parks.push({ x: bx + 20, y: by + 20, w: bw - 40, h: bh - 40, isPlaza: true, name: 'Старая площадь' });
          props.push({ kind: 'fountain', x: cx, y: cy, radius: 28, angle: 0 });
          // Cafe umbrella tables
          for (let i = 0; i < 5; i++) {
            props.push({
              kind: 'umbrella_table',
              x: bx + 54 + i * 54,
              y: by + 56,
              radius: 13,
              angle: 0,
              color: i % 2 === 0 ? '#dc2626' : '#fef3c7',
            });
          }
          props.push({ kind: 'tree', x: bx + 48, y: by + bh - 48, radius: 20, angle: 0 });
          props.push({ kind: 'tree', x: bx + bw - 48, y: by + bh - 48, radius: 20, angle: 0 });
          addPOI('Старая площадь', 'plaza', 'oldtown', cx, by + bh - 16, nid(6, 2), cx, by + bh + 18, 0, '#ea580c');
          continue;
        }

        // Industrial crane & parking lot (c=0, r=0)
        if (c === 0 && r === 0) {
          buildings.push({
            id: `b_${bCounter++}`,
            x: bx + 24,
            y: by + 24,
            w: bw * 0.56,
            h: bh * 0.54,
            height: 28,
            district: 'industrial',
            roofColor: '#525860',
            facadeColor: '#6d737a',
            trimColor: '#d97706',
            style: 'warehouse',
            windowRows: 1,
            windowCols: 5,
            windowSeed: 8,
            signText: 'СКЛАД №7',
            signColor: '#d97706',
            hasACUnits: true,
          });
          buildings.push({
            id: `b_${bCounter++}`,
            x: bx + bw * 0.68,
            y: by + 44,
            w: 72,
            h: 72,
            height: 44,
            district: 'industrial',
            roofColor: '#7c828a',
            facadeColor: '#989ea6',
            trimColor: '#4b5563',
            style: 'silo',
            windowRows: 0,
            windowCols: 0,
            windowSeed: 4,
          });
          props.push({ kind: 'crane', x: bx + bw * 0.72, y: by + bh - 62, radius: 22, angle: -0.45 });
          addPOI('Промсклад №7', 'warehouse', 'industrial', cx, by + bh - 16, nid(0, 1), cx, by + bh + 18, 0, '#d97706');
          continue;
        }

        // General procedural block generation!
        const pad = isRoundaboutAdj ? 36 : 24;
        const innerX = bx + pad;
        const innerY = by + pad;
        const innerW = bw - pad * 2;
        const innerH = bh - pad * 2;

        // Corner trim near roundabout so buildings never clip the ring road!
        const trimForRoundabout = (x: number, y: number, w: number, h: number) => {
          if (!isRoundaboutAdj) return true;
          const rcx = ROUNDABOUT.cx;
          const rcy = ROUNDABOUT.cy;
          const safe = ROUNDABOUT.radius + ROUNDABOUT.roadWidth * 0.62 + 12;
          const nearX = Math.max(x, Math.min(rcx, x + w));
          const nearY = Math.max(y, Math.min(rcy, y + h));
          return Math.hypot(nearX - rcx, nearY - rcy) > safe;
        };

        const subCols = district === 'oldtown' ? 3 : district === 'business' ? 2 : 2;
        const subRows = district === 'oldtown' ? 2 : 2;
        const gap = district === 'oldtown' ? 10 : 18;
        const cellW = (innerW - gap * (subCols - 1)) / subCols;
        const cellH = (innerH - gap * (subRows - 1)) / subRows;

        for (let sx = 0; sx < subCols; sx++) {
          for (let sy = 0; sy < subRows; sy++) {
            const x = innerX + sx * (cellW + gap);
            const y = innerY + sy * (cellH + gap);
            if (!trimForRoundabout(x, y, cellW, cellH)) {
              // Place a neat corner tree in the roundabout pocket
              props.push({
                kind: 'tree',
                x: x + cellW * 0.5,
                y: y + cellH * 0.5,
                radius: 17,
                angle: 0,
              });
              continue;
            }

            // Leave occasional parking or courtyard pocket
            if (rand() < 0.14 && district === 'residential') {
              parkingLots.push({ x, y, w: cellW, h: cellH });
              props.push({
                kind: 'parked_car',
                x: x + cellW * 0.35,
                y: y + cellH * 0.5,
                radius: 13,
                angle: 0,
                color: ['#475569', '#991b1b', '#e2e8f0', '#3f6212'][Math.floor(rand() * 4)],
              });
              if (rand() > 0.3) {
                props.push({
                  kind: 'parked_car',
                  x: x + cellW * 0.72,
                  y: y + cellH * 0.5,
                  radius: 13,
                  angle: Math.PI,
                  color: ['#1d4ed8', '#a16207', '#64748b'][Math.floor(rand() * 3)],
                });
              }
              continue;
            }

            const baseHeight =
              district === 'business'
                ? 58 + rand() * 48
                : district === 'downtown'
                  ? 38 + rand() * 38
                  : district === 'nightlife'
                    ? 26 + rand() * 26
                    : district === 'oldtown'
                      ? 24 + rand() * 18
                      : district === 'industrial'
                        ? 18 + rand() * 14
                        : 32 + rand() * 26;

            const roofColor = districtDef.roofPalette[Math.floor(rand() * districtDef.roofPalette.length)];
            const facadeColor = districtDef.facadePalette[Math.floor(rand() * districtDef.facadePalette.length)];
            const signs = streetSigns[district];
            const hasSign =
              (district === 'nightlife' && rand() < 0.75) ||
              (district === 'downtown' && rand() < 0.45) ||
              (district === 'oldtown' && rand() < 0.35) ||
              (district === 'business' && rand() < 0.35) ||
              rand() < 0.2;

            const signColors =
              district === 'nightlife'
                ? ['#f43f5e', '#f59e0b', '#38bdf8', '#c084fc', '#fb923c']
                : district === 'oldtown'
                  ? ['#fbbf24', '#fb923c', '#f8fafc']
                  : ['#f59e0b', '#38bdf8', '#e2e8f0', '#22c55e'];

            buildings.push({
              id: `b_${bCounter++}`,
              x: x + 2,
              y: y + 2,
              w: cellW - 4,
              h: cellH - 4,
              height: baseHeight,
              district,
              roofColor,
              facadeColor,
              trimColor: district === 'nightlife' ? '#27272a' : '#3f3f46',
              style:
                district === 'business'
                  ? 'tower'
                  : district === 'oldtown'
                    ? 'oldtown'
                    : district === 'industrial'
                      ? 'warehouse'
                      : district === 'nightlife'
                        ? 'club'
                        : 'apartment',
              windowRows: Math.max(2, Math.floor(baseHeight / 14)),
              windowCols: Math.max(2, Math.floor(cellW / 24)),
              windowSeed: Math.floor(rand() * 1000),
              signText: hasSign ? signs[Math.floor(rand() * signs.length)] : undefined,
              signColor: hasSign ? signColors[Math.floor(rand() * signColors.length)] : undefined,
              hasACUnits: district !== 'oldtown' && rand() > 0.35,
              hasSkylight: district === 'business' && rand() > 0.55,
            });
          }
        }

        // Add occasional street trees along block border
        if (district === 'residential' || district === 'oldtown' || district === 'downtown') {
          if (rand() > 0.35) {
            props.push({ kind: 'tree', x: bx + 14, y: cy, radius: 13 + rand() * 5, angle: 0 });
          }
          if (rand() > 0.35) {
            props.push({ kind: 'tree', x: bx + bw - 14, y: cy, radius: 13 + rand() * 5, angle: 0 });
          }
        }

        // Add a POI on most blocks for rich taxi pickup/dropoff variety
        if (rand() < 0.82 && !isRoundaboutAdj) {
          const poiKinds: Record<DistrictId, Array<{ kind: PointOfInterest['kind']; names: string[] }>> = {
            downtown: [
              { kind: 'cafe', names: ['Кофейня «Утро»', 'Бистро Центр', 'Эспрессо Бар'] },
              { kind: 'shop', names: ['Пассаж', 'Галерея', 'Книжный дом'] },
              { kind: 'bus_stop', names: ['Ост. Центральная', 'Ост. Проспект'] },
            ],
            business: [
              { kind: 'office', names: ['БЦ Север', 'Офис-Плаза', 'Финансовый центр'] },
              { kind: 'cafe', names: ['Ланч-кафе', 'Бизнес-бистро'] },
            ],
            residential: [
              { kind: 'apartment', names: ['Дом на Липовой', 'Тихий двор', 'ЖК Парковый'] },
              { kind: 'bus_stop', names: ['Ост. Школьная', 'Ост. Садовая'] },
            ],
            industrial: [
              { kind: 'warehouse', names: ['Логистик-центр', 'База Запад', 'Заводской въезд'] },
            ],
            oldtown: [
              { kind: 'cafe', names: ['Старая пекарня', 'Трактир', 'Терраса у реки'] },
              { kind: 'shop', names: ['Антикварная лавка', 'Мастерская'] },
            ],
            nightlife: [
              { kind: 'club', names: ['Клуб Неон', 'Бар Полуночь', 'Джаз-холл', 'Лаунж 24'] },
              { kind: 'cafe', names: ['Ночной дайнер', 'Рамен-бар'] },
            ],
          };
          const opts = poiKinds[district];
          const pick = opts[Math.floor(rand() * opts.length)];
          const name = pick.names[Math.floor(rand() * pick.names.length)];
          const curbBottom = r < ROW_Y.length - 2;
          const curbY = curbBottom ? by + bh + 18 : by - 18;
          const targetNode = curbBottom ? nid(c + 1, r + 1) : nid(c, r);
          if (pick.kind === 'bus_stop') {
            props.push({ kind: 'bus_shelter', x: cx, y: curbBottom ? by + bh - 8 : by + 8, radius: 16, angle: 0 });
          }
          addPOI(
            name,
            pick.kind,
            district,
            cx,
            curbBottom ? by + bh - 12 : by + 12,
            targetNode,
            cx,
            curbY,
            curbBottom ? 0 : Math.PI,
            districtDef.accentColor,
          );
        }
      }
    }

    return {
      network,
      buildings,
      props,
      pois,
      bridges,
      parks,
      parkingLots,
      sidewalkPolys,
      districts: DISTRICTS,
    };
  }
}
