import { RainDrop, WeatherType } from './types';

export const WEATHER_LABELS: Record<WeatherType, string> = {
  sunny: 'Ясно',
  cloudy: 'Облачно',
  rain: 'Дождь',
  heavy_rain: 'Ливень',
  fog: 'Туман',
  storm: 'Гроза',
};

const WEATHER_SEQUENCE: WeatherType[] = [
  'cloudy',
  'rain',
  'heavy_rain',
  'storm',
  'cloudy',
  'sunny',
  'sunny',
  'fog',
];

export class WeatherSystem {
  public current: WeatherType = 'cloudy';
  public target: WeatherType = 'cloudy';
  public wetness = 0.25; // 0..1 visual wet asphalt sheen
  public rainIntensity = 0; // 0..1
  public fogIntensity = 0; // 0..1
  public cloudiness = 0.28; // 0..1
  public lightningFlash = 0; // 0..1
  public thunderPending = false;
  public weatherTimer = 55; // seconds before next shift
  private stormLightningTimer = 4;
  private seqIndex = 0;
  public rainDrops: RainDrop[] = [];
  private rngState = 1337;

  constructor() {
    // Pre-allocate pooled raindrops (PSP-friendly fixed pool!)
    for (let i = 0; i < 160; i++) {
      this.rainDrops.push({
        x: Math.random(),
        y: Math.random(),
        len: 10 + Math.random() * 14,
        speed: 0.75 + Math.random() * 0.55,
        alpha: 0.22 + Math.random() * 0.28,
      });
    }
  }

  private rand(): number {
    this.rngState = (this.rngState * 1664525 + 1013904223) >>> 0;
    return this.rngState / 4294967296;
  }

  public setWeather(next: WeatherType): void {
    this.current = next;
    this.target = next;
    this.weatherTimer = 65 + this.rand() * 55;
  }

  public update(dt: number): { changed: boolean; next: WeatherType; thunder: boolean } {
    let changed = false;
    let thunder = false;

    this.weatherTimer -= dt;
    if (this.weatherTimer <= 0) {
      this.seqIndex = (this.seqIndex + 1 + Math.floor(this.rand() * 2)) % WEATHER_SEQUENCE.length;
      const next = WEATHER_SEQUENCE[this.seqIndex];
      if (next !== this.current) {
        this.current = next;
        this.target = next;
        changed = true;
      }
      this.weatherTimer = 60 + this.rand() * 55;
    }

    const goalRain =
      this.current === 'rain'
        ? 0.55
        : this.current === 'heavy_rain'
          ? 0.9
          : this.current === 'storm'
            ? 1.0
            : 0;
    const goalFog =
      this.current === 'fog' ? 0.65 : this.current === 'heavy_rain' ? 0.2 : this.current === 'storm' ? 0.25 : 0;
    const goalCloud =
      this.current === 'sunny'
        ? 0.0
        : this.current === 'cloudy'
          ? 0.35
          : this.current === 'fog'
            ? 0.52
            : this.current === 'rain'
              ? 0.65
              : 0.85;

    this.rainIntensity += (goalRain - this.rainIntensity) * Math.min(1, dt * 0.45);
    this.fogIntensity += (goalFog - this.fogIntensity) * Math.min(1, dt * 0.35);
    this.cloudiness += (goalCloud - this.cloudiness) * Math.min(1, dt * 0.35);

    // Road dries slowly, gets wet faster in rain
    if (this.rainIntensity > 0.1) {
      this.wetness = Math.min(1, this.wetness + dt * 0.06 * this.rainIntensity);
    } else {
      this.wetness = Math.max(0, this.wetness - dt * 0.014);
    }

    // Lightning in thunderstorm
    this.lightningFlash = Math.max(0, this.lightningFlash - dt * 2.8);
    if (this.current === 'storm') {
      this.stormLightningTimer -= dt;
      if (this.stormLightningTimer <= 0) {
        this.lightningFlash = 0.85;
        thunder = true;
        this.stormLightningTimer = 7 + this.rand() * 11;
      }
    }

    // Update pooled rain drops (normalized 0..1 screen coordinates)
    if (this.rainIntensity > 0.05) {
      const wind = this.current === 'storm' ? 0.28 : 0.14;
      const activeCount = Math.floor(this.rainDrops.length * this.rainIntensity);
      for (let i = 0; i < activeCount; i++) {
        const d = this.rainDrops[i];
        d.x += wind * d.speed * dt;
        d.y += d.speed * (1.2 + this.rainIntensity * 0.6) * dt;
        if (d.y > 1.05 || d.x > 1.05) {
          d.y = -0.05;
          d.x = this.rand() * 1.1 - 0.1;
        }
      }
    }

    return { changed, next: this.current, thunder };
  }

  public getGripMultiplier(): number {
    // Lower grip when roads are wet -> longer braking distances & careful turns
    return 1.0 - this.wetness * 0.28;
  }

  public getSpeedSafetyFactor(): number {
    if (this.current === 'storm') return 0.72;
    if (this.current === 'heavy_rain') return 0.8;
    if (this.current === 'fog') return 0.76;
    if (this.current === 'rain') return 0.88;
    return 1.0;
  }

  public isRaining(): boolean {
    return this.rainIntensity > 0.18;
  }

  public getLabel(): string {
    return WEATHER_LABELS[this.current];
  }
}
