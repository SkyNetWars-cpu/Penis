export type DistrictId =
  | 'downtown'
  | 'business'
  | 'residential'
  | 'industrial'
  | 'oldtown'
  | 'nightlife';

export type SurfaceType = 'asphalt' | 'cobble' | 'bridge';

export type TimePhase = 'morning' | 'day' | 'evening' | 'night';

export type WeatherType =
  | 'sunny'
  | 'cloudy'
  | 'rain'
  | 'heavy_rain'
  | 'fog'
  | 'storm';

export type VehicleKind =
  | 'player_taxi'
  | 'sedan'
  | 'taxi'
  | 'bus'
  | 'truck'
  | 'van'
  | 'motorcycle'
  | 'police'
  | 'ambulance'
  | 'fire';

export type DriverPersonality =
  | 'cautious'
  | 'aggressive'
  | 'slow'
  | 'nervous'
  | 'weaver'
  | 'lawful';

export type PassengerType =
  | 'regular'
  | 'late'
  | 'wealthy'
  | 'tourist'
  | 'night'
  | 'luggage'
  | 'family'
  | 'friends'
  | 'nervous'
  | 'hurried';

export type CameraMode =
  | 'follow'
  | 'overview'
  | 'district'
  | 'event'
  | 'cinematic';

export type TaxiMissionState =
  | 'idle'
  | 'heading_to_pickup'
  | 'waiting_for_passenger'
  | 'boarding'
  | 'heading_to_dropoff'
  | 'alighting'
  | 'heading_to_gas'
  | 'refueling'
  | 'heading_to_service'
  | 'servicing';

export interface Vec2 {
  x: number;
  y: number;
}

export interface DistrictDef {
  id: DistrictId;
  name: string;
  bounds: { x: number; y: number; w: number; h: number };
  baseTrafficMult: number;
  pedMult: number;
  accentColor: string;
  roofPalette: string[];
  facadePalette: string[];
}

export type POIKind =
  | 'station'
  | 'hospital'
  | 'mall'
  | 'park'
  | 'plaza'
  | 'cafe'
  | 'shop'
  | 'club'
  | 'gas_station'
  | 'service_station'
  | 'bus_stop'
  | 'parking'
  | 'warehouse'
  | 'office'
  | 'apartment';

export interface PointOfInterest {
  id: string;
  name: string;
  kind: POIKind;
  district: DistrictId;
  x: number;
  y: number;
  nodeId: string;
  curbX: number;
  curbY: number;
  heading: number;
  color: string;
}

export interface Building {
  id: string;
  x: number;
  y: number;
  w: number;
  h: number;
  height: number; // extruded 2.5D height
  district: DistrictId;
  roofColor: string;
  facadeColor: string;
  trimColor: string;
  style:
    | 'tower'
    | 'apartment'
    | 'oldtown'
    | 'warehouse'
    | 'mall'
    | 'hospital'
    | 'station'
    | 'club'
    | 'cafe'
    | 'gas_canopy'
    | 'service_bay'
    | 'silo';
  windowRows: number;
  windowCols: number;
  windowSeed: number;
  signText?: string;
  signColor?: string;
  hasHelipad?: boolean;
  hasACUnits?: boolean;
  hasSkylight?: boolean;
}

export interface PropObject {
  kind:
    | 'tree'
    | 'bush'
    | 'lamp'
    | 'bench'
    | 'fountain'
    | 'statue'
    | 'crane'
    | 'bus_shelter'
    | 'pump'
    | 'parked_car'
    | 'umbrella_table';
  x: number;
  y: number;
  radius: number;
  angle: number;
  color?: string;
  secondaryColor?: string;
}

export interface RoadNode {
  id: string;
  x: number;
  y: number;
  hasTrafficLight: boolean;
  isRoundabout: boolean;
  isBridge?: boolean;
  phaseOffset: number;
  district: DistrictId;
  // Light phase computed dynamically: 0 = NS green, 1 = NS yellow, 2 = EW green, 3 = EW yellow
  lightAxis?: 'ns' | 'ew';
  lightPhase?: 0 | 1 | 2 | 3;
  lightTimer?: number;
  outEdges: string[];
  inEdges: string[];
}

export interface RoadEdge {
  id: string;
  from: string;
  to: string;
  // Lane centerline endpoints (offset for right-hand traffic)
  ax: number;
  ay: number;
  bx: number;
  by: number;
  // Road center (for rendering)
  cx1: number;
  cy1: number;
  cx2: number;
  cy2: number;
  length: number;
  dirX: number;
  dirY: number;
  heading: number;
  roadWidth: number;
  lanes: number; // lanes in this direction
  oneWay: boolean;
  surface: SurfaceType;
  speedLimit: number; // world units per second (~3.5 px/s = 1 km/h -> 175 = 50 km/h)
  district: DistrictId;
  isBridge: boolean;
  isRoundabout: boolean;
  // Dynamic simulation state
  blockedUntil: number;
  blockedReason?: 'accident' | 'roadworks' | 'breakdown' | 'police';
  congestionCost: number;
  hasCrosswalkStart: boolean;
  hasCrosswalkEnd: boolean;
}

export interface Crosswalk {
  x1: number;
  y1: number;
  x2: number;
  y2: number;
  cx: number;
  cy: number;
  nx: number;
  ny: number;
  nodeId: string;
  axis: 'ns' | 'ew';
  width: number;
}

export interface RiverBridge {
  y: number;
  xStart: number;
  xEnd: number;
  width: number;
}

export interface RoundaboutDef {
  cx: number;
  cy: number;
  radius: number;
  roadWidth: number;
}

export interface VehiclePhysicsState {
  x: number;
  y: number;
  vx: number;
  vy: number;
  speed: number;
  accel: number;
  heading: number;
  angularVel: number;
  steerAngle: number; // radians front wheel turn
  gear: number; // -1, 0, 1..5
  rpm: number; // 0..1
  throttle: number; // 0..1
  brake: number; // 0..1
  pitch: number; // suspension dive/squat (-1..1)
  roll: number; // body lean (-1..1)
  vib: number; // subtle engine/road vibration
  damage: number; // 0..100 (100 = wrecked)
  tireWear: number; // 0..100
  fuel: number; // 0..100
}

export interface Vehicle {
  id: string;
  kind: VehicleKind;
  personality: DriverPersonality;
  length: number;
  width: number;
  mass: number;
  maxSpeed: number;
  accelPower: number;
  brakePower: number;
  color: string;
  secondaryColor: string;
  phys: VehiclePhysicsState;
  // Navigation
  currentEdgeId: string | null;
  routeEdgeIds: string[];
  routeIndex: number;
  laneOffset: number;
  targetLaneOffset: number;
  desiredSpeedFactor: number;
  // Signals & animation
  blinker: 'none' | 'left' | 'right' | 'hazard';
  blinkerTimer: number;
  headlightsOn: boolean;
  braking: boolean;
  reversing: boolean;
  doorOpenLeft: number; // 0..1
  doorOpenRight: number; // 0..1
  sirenActive: boolean;
  sirenPhase: number;
  // AI timers
  stopTimer: number;
  stuckTimer: number;
  honkCooldown: number;
  rerouteCooldown: number;
  atBusStopTimer: number;
  incidentState?: 'normal' | 'broken' | 'crashed' | 'pulled_over';
  incidentTimer: number;
  smokeTimer: number;
  // LOD
  lodZone: 0 | 1 | 2 | 3;
  // Taxi specific
  isPlayerTaxi?: boolean;
  passengerCount: number;
}

export type PedestrianState =
  | 'walking'
  | 'waiting_cross'
  | 'crossing'
  | 'standing_cafe'
  | 'waiting_bus'
  | 'hailing_taxi'
  | 'boarding_taxi'
  | 'alighting_taxi'
  | 'running_cross'
  | 'dropped_item'
  | 'fleeing';

export interface Pedestrian {
  id: string;
  x: number;
  y: number;
  vx: number;
  vy: number;
  heading: number;
  speed: number;
  state: PedestrianState;
  targetX: number;
  targetY: number;
  waitTimer: number;
  walkCycle: number;
  shirtColor: string;
  pantsColor: string;
  hairColor: string;
  umbrellaColor: string | null;
  hasBag: boolean;
  crosswalkIndex: number;
  targetTaxiId?: string;
  droppedItemTimer?: number;
  active: boolean;
  lodZone: 0 | 1 | 2 | 3;
}

export interface PassengerOrder {
  id: string;
  name: string;
  type: PassengerType;
  typeLabel: string;
  pickupPOI: PointOfInterest;
  dropoffPOI: PointOfInterest;
  fareBase: number;
  estimatedFare: number;
  tipBonus: number;
  distanceUnits: number;
  patience: number; // 0..100
  maxPatience: number;
  satisfaction: number; // 0..100
  speedPref: 'fast' | 'normal' | 'safe';
  count: number;
  hasLuggage: boolean;
  createdAt: number;
  waitElapsed: number;
  complaintText?: string;
  complaintTimer: number;
  shirtColor: string;
  hairColor: string;
  pedId?: string;
}

export type CityEventKind =
  | 'accident'
  | 'breakdown'
  | 'roadworks'
  | 'ambulance'
  | 'fire'
  | 'police_stop'
  | 'jaywalker'
  | 'order_cancel'
  | 'bus_crowd'
  | 'weather_shift'
  | 'traffic_jam';

export interface CityEvent {
  id: string;
  kind: CityEventKind;
  title: string;
  description: string;
  x: number;
  y: number;
  edgeId?: string;
  vehicleIds: string[];
  startTime: number;
  duration: number;
  remaining: number;
  active: boolean;
  severity: 'info' | 'warning' | 'alert';
}

export interface Particle {
  active: boolean;
  kind: 'smoke' | 'spark' | 'splash' | 'drop_item';
  x: number;
  y: number;
  vx: number;
  vy: number;
  life: number;
  maxLife: number;
  size: number;
  color: string;
}

export interface SkidMark {
  x1: number;
  y1: number;
  x2: number;
  y2: number;
  alpha: number;
  width: number;
}

export interface RainDrop {
  x: number;
  y: number;
  len: number;
  speed: number;
  alpha: number;
}

export type UpgradeKey =
  | 'engine'
  | 'brakes'
  | 'suspension'
  | 'tires'
  | 'capacity'
  | 'comfort'
  | 'navigation'
  | 'reliability';

export interface UpgradeState {
  engine: number;
  brakes: number;
  suspension: number;
  tires: number;
  capacity: number;
  comfort: number;
  navigation: number;
  reliability: number;
}

export interface EconomyState {
  balance: number;
  totalEarned: number;
  totalSpent: number;
  completedTrips: number;
  cancelledTrips: number;
  totalDistanceKm: number;
  rating: number; // 1..5
  upgrades: UpgradeState;
}

export interface CameraState {
  mode: CameraMode;
  x: number;
  y: number;
  targetX: number;
  targetY: number;
  zoom: number;
  targetZoom: number;
  tilt: number; // subtle parallax extrusion factor
  idleSinceUserInput: number;
  districtCycleIndex: number;
  districtTimer: number;
  eventFocusId: string | null;
  eventFocusTimer: number;
  userDragging: boolean;
  shake: number;
}

export interface HUDNotification {
  id: string;
  text: string;
  subtext?: string;
  tone: 'info' | 'warning' | 'success' | 'alert';
  ttl: number;
  maxTtl: number;
}

export interface CitySnapshot {
  timeFormatted: string;
  dayName: string;
  timePhase: TimePhase;
  phaseLabel: string;
  weather: WeatherType;
  weatherLabel: string;
  districtName: string;
  taxiSpeedKmh: number;
  taxiFuel: number;
  taxiCondition: number;
  taxiTireHealth: number;
  missionState: TaxiMissionState;
  missionLabel: string;
  activeOrder: PassengerOrder | null;
  balance: number;
  completedTrips: number;
  rating: number;
  upgrades: UpgradeState;
  cameraMode: CameraMode;
  simSpeed: number;
  paused: boolean;
  audioEnabled: boolean;
  pspRetro: boolean;
  notifications: HUDNotification[];
  activeEventsCount: number;
  trafficCount: number;
  pedestrianCount: number;
  fps: number;
}
