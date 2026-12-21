import { EconomyState, UpgradeKey } from './types';

export interface UpgradeMeta {
  key: UpgradeKey;
  label: string;
  desc: string;
  baseCost: number;
  maxLevel: number;
}

export const UPGRADE_CATALOG: UpgradeMeta[] = [
  { key: 'engine', label: 'Двигатель', desc: 'Ускорение и максимальная скорость', baseCost: 650, maxLevel: 5 },
  { key: 'brakes', label: 'Тормоза', desc: 'Короткий тормозной путь', baseCost: 520, maxLevel: 5 },
  { key: 'suspension', label: 'Подвеска', desc: 'Меньше кренов и вибраций', baseCost: 580, maxLevel: 5 },
  { key: 'tires', label: 'Шины', desc: 'Лучше сцепление в дождь', baseCost: 480, maxLevel: 5 },
  { key: 'capacity', label: 'Вместимость', desc: 'Больше мест для групп и семей', baseCost: 700, maxLevel: 3 },
  { key: 'comfort', label: 'Комфорт', desc: 'Выше чаевые и рейтинг', baseCost: 620, maxLevel: 5 },
  { key: 'navigation', label: 'Навигация', desc: 'Умный объезд пробок и ДТП', baseCost: 560, maxLevel: 3 },
  { key: 'reliability', label: 'Надёжность', desc: 'Меньше износ и расход топлива', baseCost: 600, maxLevel: 5 },
];

export function createInitialEconomy(): EconomyState {
  return {
    balance: 1450,
    totalEarned: 1450,
    totalSpent: 0,
    completedTrips: 0,
    cancelledTrips: 0,
    totalDistanceKm: 0,
    rating: 4.7,
    upgrades: {
      engine: 1,
      brakes: 1,
      suspension: 1,
      tires: 1,
      capacity: 1,
      comfort: 1,
      navigation: 1,
      reliability: 1,
    },
  };
}

export class EconomySystem {
  public state: EconomyState;

  constructor(initial?: EconomyState | null) {
    this.state = initial ?? createInitialEconomy();
  }

  public getUpgradeCost(key: UpgradeKey): number {
    const meta = UPGRADE_CATALOG.find((u) => u.key === key);
    if (!meta) return 9999;
    const lvl = this.state.upgrades[key];
    return Math.round(meta.baseCost * Math.pow(1.55, lvl - 1));
  }

  public canBuyUpgrade(key: UpgradeKey): boolean {
    const meta = UPGRADE_CATALOG.find((u) => u.key === key);
    if (!meta) return false;
    return this.state.upgrades[key] < meta.maxLevel && this.state.balance >= this.getUpgradeCost(key);
  }

  public buyUpgrade(key: UpgradeKey): boolean {
    if (!this.canBuyUpgrade(key)) return false;
    const cost = this.getUpgradeCost(key);
    this.state.balance -= cost;
    this.state.totalSpent += cost;
    this.state.upgrades[key]++;
    return true;
  }

  public addFare(payout: number, tip: number): void {
    const total = payout + tip;
    this.state.balance += total;
    this.state.totalEarned += total;
    this.state.completedTrips++;
    this.state.rating = Math.min(5.0, +(this.state.rating * 0.92 + (tip > 0 ? 5.0 : 4.3) * 0.08).toFixed(2));
  }

  public recordCancel(): void {
    this.state.cancelledTrips++;
    this.state.rating = Math.max(3.2, +(this.state.rating - 0.08).toFixed(2));
  }

  public spendMaintenance(amount: number): void {
    const actual = Math.min(this.state.balance, amount);
    this.state.balance -= actual;
    this.state.totalSpent += actual;
  }
}
