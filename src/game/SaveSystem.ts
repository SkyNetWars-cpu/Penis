import { EconomyState } from './types';

const SAVE_KEY = 'autonomous_city_street_life_save_v1';

export class SaveSystem {
  public load(): EconomyState | null {
    try {
      const raw = localStorage.getItem(SAVE_KEY);
      if (!raw) return null;
      const parsed = JSON.parse(raw) as EconomyState;
      if (typeof parsed?.balance !== 'number' || !parsed?.upgrades) return null;
      return parsed;
    } catch {
      return null;
    }
  }

  public save(state: EconomyState): void {
    try {
      localStorage.setItem(SAVE_KEY, JSON.stringify(state));
    } catch {
      // ignore quota errors
    }
  }

  public clear(): void {
    try {
      localStorage.removeItem(SAVE_KEY);
    } catch {
      // ignore
    }
  }
}
