import { TimePhase } from './types';

export const DAY_NAMES = ['Пн', 'Вт', 'Ср', 'Чт', 'Пт', 'Сб', 'Вс'];

export interface LightingPalette {
  ambientOverlay: string; // rgba tint drawn over city
  ambientAlpha: number;
  shadowOffsetX: number;
  shadowOffsetY: number;
  shadowAlpha: number;
  lampsOn: boolean;
  lampIntensity: number;
  headlightsOn: boolean;
  windowsLitRatio: number;
  skyTopTint: string;
}

export class TimeSystem {
  // Minutes since Monday 00:00 (starts at 17:40 Friday — atmospheric golden dusk approaching evening!)
  public totalMinutes = 4 * 1440 + 17 * 60 + 40;
  // Game minutes per real second at 1x speed (1.5 min/sec => full 24h cycle in ~16 minutes, nice golden transitions!)
  public minutesPerSecond = 2.0;

  public update(dt: number): void {
    this.totalMinutes = (this.totalMinutes + dt * this.minutesPerSecond) % (7 * 1440);
  }

  public getDayIndex(): number {
    return Math.floor(this.totalMinutes / 1440) % 7;
  }

  public getDayName(): string {
    return DAY_NAMES[this.getDayIndex()];
  }

  public getHourFloat(): number {
    return (this.totalMinutes % 1440) / 60;
  }

  public getTimeFormatted(): string {
    const dayMins = Math.floor(this.totalMinutes % 1440);
    const h = Math.floor(dayMins / 60);
    const m = dayMins % 60;
    return `${String(h).padStart(2, '0')}:${String(m).padStart(2, '0')}`;
  }

  public getPhase(): TimePhase {
    const h = this.getHourFloat();
    if (h >= 5.5 && h < 10.5) return 'morning';
    if (h >= 10.5 && h < 17.5) return 'day';
    if (h >= 17.5 && h < 21.0) return 'evening';
    return 'night';
  }

  public getPhaseLabel(): string {
    switch (this.getPhase()) {
      case 'morning':
        return 'Утро';
      case 'day':
        return 'День';
      case 'evening':
        return 'Вечер';
      case 'night':
        return 'Ночь';
    }
  }

  public isNight(): boolean {
    const h = this.getHourFloat();
    return h >= 20.5 || h < 6.0;
  }

  public getTrafficMultiplier(): number {
    const h = this.getHourFloat();
    if ((h >= 7.5 && h <= 10.0) || (h >= 17.0 && h <= 20.0)) return 1.15; // Rush hour
    if (h >= 10.0 && h < 17.0) return 0.92;
    if (h >= 20.0 && h < 23.5) return 0.78;
    return 0.45; // Late night
  }

  public getPedestrianMultiplier(): number {
    const h = this.getHourFloat();
    if (h >= 8 && h < 21) return 1.0;
    if (h >= 21 && h < 24) return 0.65;
    if (h >= 6 && h < 8) return 0.55;
    return 0.25;
  }

  public getOrderDemandMultiplier(): number {
    const h = this.getHourFloat();
    if (h >= 18 && h <= 23) return 1.35; // Evening/nightlife peak
    if (h >= 7 && h <= 10) return 1.25; // Morning commute
    if (h >= 0 && h <= 4) return 0.85;
    return 1.0;
  }

  public getLighting(cloudiness: number): LightingPalette {
    const h = this.getHourFloat();

    let r = 0;
    let g = 0;
    let b = 0;
    let alpha = 0;
    let lamps = 0;
    let shadowX = 10;
    let shadowY = 12;
    let shadowAlpha = 0.28;
    let windowsLit = 0.1;

    if (h >= 5 && h < 8) {
      // Dawn / morning golden mist
      const t = (h - 5) / 3;
      r = Math.round(28 + (255 - 28) * t * 0.45);
      g = Math.round(32 + (190 - 32) * t * 0.42);
      b = Math.round(68 + (140 - 68) * t * 0.25);
      alpha = 0.36 * (1 - t) + 0.08 * t;
      lamps = Math.max(0, 1 - t * 1.4);
      shadowX = -14 + t * 8;
      shadowY = 10 + t * 2;
      shadowAlpha = 0.22 + t * 0.08;
      windowsLit = 0.45 * (1 - t) + 0.1 * t;
    } else if (h >= 8 && h < 17) {
      // Daylight
      const noonDist = Math.abs(h - 12.5) / 4.5;
      r = 255;
      g = 248;
      b = 230;
      alpha = 0.03 + noonDist * 0.03;
      lamps = 0;
      shadowX = (h - 12.5) * 2.2;
      shadowY = 10 + noonDist * 5;
      shadowAlpha = 0.29;
      windowsLit = 0.05;
    } else if (h >= 17 && h < 20.5) {
      // Golden hour -> amber evening -> indigo dusk
      const t = (h - 17) / 3.5;
      if (t < 0.55) {
        const k = t / 0.55;
        r = Math.round(235 - k * 140);
        g = Math.round(135 - k * 90);
        b = Math.round(65 + k * 25);
        alpha = 0.11 + k * 0.18;
      } else {
        const k = (t - 0.55) / 0.45;
        r = Math.round(95 - k * 82);
        g = Math.round(45 - k * 27);
        b = Math.round(90 - k * 42);
        alpha = 0.29 + k * 0.21;
      }
      lamps = Math.min(1, Math.max(0, (t - 0.22) * 1.55));
      shadowX = 10 + t * 8;
      shadowY = 12 - t * 3;
      shadowAlpha = 0.32 * (1 - t * 0.35);
      windowsLit = 0.1 + t * 0.72;
    } else {
      // Deep atmospheric mid-2000s urban night (never pitch black — legible navy-indigo!)
      r = 12;
      g = 18;
      b = 42;
      alpha = 0.48;
      lamps = 1;
      shadowX = 8;
      shadowY = 8;
      shadowAlpha = 0.16;
      windowsLit = 0.78;
    }

    // Cloud/rain cooling & darkening
    if (cloudiness > 0.05) {
      r = Math.round(r * (1 - cloudiness * 0.4) + 28 * cloudiness * 0.4);
      g = Math.round(g * (1 - cloudiness * 0.35) + 38 * cloudiness * 0.35);
      b = Math.round(b * (1 - cloudiness * 0.25) + 58 * cloudiness * 0.25);
      alpha = Math.min(0.6, alpha + cloudiness * 0.14);
      if (cloudiness > 0.55) {
        lamps = Math.max(lamps, (cloudiness - 0.55) * 1.6);
        windowsLit = Math.max(windowsLit, 0.45);
      }
    }

    return {
      ambientOverlay: `rgb(${r}, ${g}, ${b})`,
      ambientAlpha: alpha,
      shadowOffsetX: shadowX,
      shadowOffsetY: shadowY,
      shadowAlpha,
      lampsOn: lamps > 0.15,
      lampIntensity: lamps,
      headlightsOn: lamps > 0.12 || cloudiness > 0.5,
      windowsLitRatio: windowsLit,
      skyTopTint: `rgba(${r}, ${g}, ${b}, ${Math.min(0.25, alpha)})`,
    };
  }
}
