import { PassengerOrder, PassengerType, PointOfInterest, TimePhase } from './types';

interface PassengerArchetype {
  type: PassengerType;
  label: string;
  fareMult: number;
  patience: number;
  speedPref: 'fast' | 'normal' | 'safe';
  countMin: number;
  countMax: number;
  luggageChance: number;
}

const ARCHETYPES: PassengerArchetype[] = [
  { type: 'regular', label: 'Обычный пассажир', fareMult: 1.0, patience: 100, speedPref: 'normal', countMin: 1, countMax: 1, luggageChance: 0.2 },
  { type: 'late', label: 'Опаздывает на встречу', fareMult: 1.35, patience: 62, speedPref: 'fast', countMin: 1, countMax: 1, luggageChance: 0.1 },
  { type: 'wealthy', label: 'VIP-клиент', fareMult: 1.85, patience: 88, speedPref: 'normal', countMin: 1, countMax: 1, luggageChance: 0.35 },
  { type: 'tourist', label: 'Турист', fareMult: 1.3, patience: 120, speedPref: 'safe', countMin: 1, countMax: 2, luggageChance: 0.85 },
  { type: 'night', label: 'Ночной гость', fareMult: 1.45, patience: 92, speedPref: 'normal', countMin: 1, countMax: 2, luggageChance: 0.05 },
  { type: 'luggage', label: 'С большим багажом', fareMult: 1.25, patience: 95, speedPref: 'safe', countMin: 1, countMax: 1, luggageChance: 1.0 },
  { type: 'family', label: 'Семья', fareMult: 1.4, patience: 105, speedPref: 'safe', countMin: 3, countMax: 4, luggageChance: 0.5 },
  { type: 'friends', label: 'Компания друзей', fareMult: 1.5, patience: 85, speedPref: 'normal', countMin: 2, countMax: 4, luggageChance: 0.1 },
  { type: 'nervous', label: 'Нервный клиент', fareMult: 1.15, patience: 74, speedPref: 'safe', countMin: 1, countMax: 1, luggageChance: 0.15 },
  { type: 'hurried', label: 'Просит ехать быстрее', fareMult: 1.45, patience: 68, speedPref: 'fast', countMin: 1, countMax: 1, luggageChance: 0.1 },
];

const NAMES = [
  'Алексей',
  'Мария',
  'Дмитрий',
  'Анна',
  'Игорь',
  'Елена',
  'Сергей',
  'Ольга',
  'Артём',
  'Наталья',
  'Максим',
  'Виктория',
  'Павел',
  'София',
  'Кирилл',
  'Дарья',
];

const SHIRTS = ['#e11d48', '#2563eb', '#059669', '#d97706', '#7c3aed', '#f8fafc', '#0284c7'];
const HAIRS = ['#1c1917', '#451a03', '#78350f', '#a16207'];

export class PassengerSystem {
  private nextOrderId = 1;

  public generateOrder(
    pois: PointOfInterest[],
    timePhase: TimePhase,
    simTime: number,
    comfortLevel: number,
    capacityLevel: number,
  ): PassengerOrder {
    const valid = pois.filter(
      (p) => p.kind !== 'gas_station' && p.kind !== 'service_station',
    );
    const pickup = valid[Math.floor(Math.random() * valid.length)] ?? pois[0];
    let dropoff = valid[Math.floor(Math.random() * valid.length)] ?? pois[0];
    let tries = 0;
    while (
      (dropoff.id === pickup.id || Math.hypot(dropoff.x - pickup.x, dropoff.y - pickup.y) < 420) &&
      tries++ < 15
    ) {
      dropoff = valid[Math.floor(Math.random() * valid.length)] ?? pois[0];
    }

    const pool = ARCHETYPES.filter((a) => {
      if (a.type === 'night' && timePhase !== 'night' && timePhase !== 'evening') return false;
      return true;
    });
    const arch = pool[Math.floor(Math.random() * pool.length)];

    const dist = Math.hypot(dropoff.curbX - pickup.curbX, dropoff.curbY - pickup.curbY);
    const baseFare = Math.round((180 + dist * 0.24) * arch.fareMult * (1 + (comfortLevel - 1) * 0.08));
    const maxSeats = 3 + capacityLevel;
    const rawCount = arch.countMin + Math.floor(Math.random() * (arch.countMax - arch.countMin + 1));

    return {
      id: `ord_${this.nextOrderId++}`,
      name: NAMES[Math.floor(Math.random() * NAMES.length)],
      type: arch.type,
      typeLabel: arch.label,
      pickupPOI: pickup,
      dropoffPOI: dropoff,
      fareBase: baseFare,
      estimatedFare: baseFare,
      tipBonus: Math.round(baseFare * (arch.type === 'wealthy' ? 0.35 : 0.16)),
      distanceUnits: dist,
      patience: arch.patience,
      maxPatience: arch.patience,
      satisfaction: 95,
      speedPref: arch.speedPref,
      count: Math.min(maxSeats, rawCount),
      hasLuggage: Math.random() < arch.luggageChance,
      createdAt: simTime,
      waitElapsed: 0,
      complaintTimer: 0,
      shirtColor: SHIRTS[Math.floor(Math.random() * SHIRTS.length)],
      hairColor: HAIRS[Math.floor(Math.random() * HAIRS.length)],
    };
  }
}
