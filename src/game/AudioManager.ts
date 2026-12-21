import { Vehicle } from './types';

// Procedural spatial Web Audio soundscape (zero external files, PSP-style channel cap!)
export class AudioManager {
  private ctx: AudioContext | null = null;
  public enabled = false;
  private masterGain: GainNode | null = null;
  private engineOsc: OscillatorNode | null = null;
  private engineGain: GainNode | null = null;
  private rainGain: GainNode | null = null;
  private rainFilter: BiquadFilterNode | null = null;
  private cityHumGain: GainNode | null = null;
  private sirenOsc: OscillatorNode | null = null;
  private sirenGain: GainNode | null = null;
  private sirenPhase = 0;

  public toggle(): boolean {
    if (!this.enabled) {
      this.init();
      this.enabled = true;
      if (this.ctx?.state === 'suspended') {
        void this.ctx.resume();
      }
      if (this.masterGain && this.ctx) {
        this.masterGain.gain.setTargetAtTime(0.32, this.ctx.currentTime, 0.15);
      }
    } else {
      this.enabled = false;
      if (this.masterGain && this.ctx) {
        this.masterGain.gain.setTargetAtTime(0.0, this.ctx.currentTime, 0.12);
      }
    }
    return this.enabled;
  }

  private init(): void {
    if (this.ctx) return;
    const AudioCtx = window.AudioContext || (window as unknown as { webkitAudioContext: typeof AudioContext }).webkitAudioContext;
    if (!AudioCtx) return;

    this.ctx = new AudioCtx();
    this.masterGain = this.ctx.createGain();
    this.masterGain.gain.value = 0.0;
    this.masterGain.connect(this.ctx.destination);

    // 1. Subtle urban ambience noise bed (filtered pink-ish noise)
    const bufferSize = this.ctx.sampleRate * 2;
    const noiseBuffer = this.ctx.createBuffer(1, bufferSize, this.ctx.sampleRate);
    const data = noiseBuffer.getChannelData(0);
    let lastOut = 0;
    for (let i = 0; i < bufferSize; i++) {
      const white = Math.random() * 2 - 1;
      data[i] = (lastOut + 0.02 * white) / 1.02;
      lastOut = data[i];
      data[i] *= 2.4;
    }

    const cityNoise = this.ctx.createBufferSource();
    cityNoise.buffer = noiseBuffer;
    cityNoise.loop = true;
    const cityFilter = this.ctx.createBiquadFilter();
    cityFilter.type = 'lowpass';
    cityFilter.frequency.value = 260;
    this.cityHumGain = this.ctx.createGain();
    this.cityHumGain.gain.value = 0.16;
    cityNoise.connect(cityFilter);
    cityFilter.connect(this.cityHumGain);
    this.cityHumGain.connect(this.masterGain);
    cityNoise.start();

    // 2. Rain layer (bandpass noise scaled dynamically by rainIntensity)
    const rainNoise = this.ctx.createBufferSource();
    rainNoise.buffer = noiseBuffer;
    rainNoise.loop = true;
    this.rainFilter = this.ctx.createBiquadFilter();
    this.rainFilter.type = 'bandpass';
    this.rainFilter.frequency.value = 1350;
    this.rainFilter.Q.value = 0.7;
    this.rainGain = this.ctx.createGain();
    this.rainGain.gain.value = 0;
    rainNoise.connect(this.rainFilter);
    this.rainFilter.connect(this.rainGain);
    this.rainGain.connect(this.masterGain);
    rainNoise.start();

    // 3. Player taxi engine synth (warm muted sawtooth through lowpass)
    this.engineOsc = this.ctx.createOscillator();
    this.engineOsc.type = 'sawtooth';
    this.engineOsc.frequency.value = 54;
    const engFilter = this.ctx.createBiquadFilter();
    engFilter.type = 'lowpass';
    engFilter.frequency.value = 220;
    this.engineGain = this.ctx.createGain();
    this.engineGain.gain.value = 0.06;
    this.engineOsc.connect(engFilter);
    engFilter.connect(this.engineGain);
    this.engineGain.connect(this.masterGain);
    this.engineOsc.start();

    // 4. Spatial emergency siren oscillator
    this.sirenOsc = this.ctx.createOscillator();
    this.sirenOsc.type = 'triangle';
    this.sirenOsc.frequency.value = 660;
    const sirenFilter = this.ctx.createBiquadFilter();
    sirenFilter.type = 'bandpass';
    sirenFilter.frequency.value = 900;
    this.sirenGain = this.ctx.createGain();
    this.sirenGain.gain.value = 0;
    this.sirenOsc.connect(sirenFilter);
    sirenFilter.connect(this.sirenGain);
    this.sirenGain.connect(this.masterGain);
    this.sirenOsc.start();
  }

  public update(
    dt: number,
    camX: number,
    camY: number,
    taxi: Vehicle,
    vehicles: Vehicle[],
    rainIntensity: number,
    trafficDensity: number,
  ): void {
    if (!this.enabled || !this.ctx || !this.engineOsc || !this.engineGain || !this.rainGain || !this.cityHumGain || !this.sirenOsc || !this.sirenGain) {
      return;
    }

    const now = this.ctx.currentTime;

    // Spatial distance attenuation for taxi engine
    const taxiDist = Math.hypot(taxi.phys.x - camX, taxi.phys.y - camY);
    const taxiAtten = Math.max(0.05, 1 - taxiDist / 900);
    const freq = 46 + taxi.phys.rpm * 74 + (taxi.phys.gear - 1) * 8;
    this.engineOsc.frequency.setTargetAtTime(freq, now, 0.08);
    this.engineGain.gain.setTargetAtTime(0.045 * taxiAtten * (0.65 + taxi.phys.throttle * 0.6), now, 0.1);

    // Rain ambience
    this.rainGain.gain.setTargetAtTime(rainIntensity * 0.34, now, 0.25);

    // City hum based on traffic density
    this.cityHumGain.gain.setTargetAtTime(0.08 + Math.min(0.2, trafficDensity * 0.14), now, 0.4);

    // Nearest active siren spatialized!
    let nearestSirenDist = Infinity;
    for (let i = 0; i < vehicles.length; i++) {
      const v = vehicles[i];
      if (!v.sirenActive) continue;
      const d = Math.hypot(v.phys.x - camX, v.phys.y - camY);
      if (d < nearestSirenDist) nearestSirenDist = d;
    }
    if (nearestSirenDist < 950) {
      this.sirenPhase += dt * 4.5;
      const wail = 640 + Math.sin(this.sirenPhase) * 230;
      const sirenVol = Math.max(0, 1 - nearestSirenDist / 950) * 0.12;
      this.sirenOsc.frequency.setTargetAtTime(wail, now, 0.06);
      this.sirenGain.gain.setTargetAtTime(sirenVol, now, 0.1);
    } else {
      this.sirenGain.gain.setTargetAtTime(0, now, 0.15);
    }
  }

  public playHorn(distToCam: number): void {
    if (!this.enabled || !this.ctx || !this.masterGain || distToCam > 700) return;
    const vol = Math.max(0.02, (1 - distToCam / 700) * 0.12);
    const now = this.ctx.currentTime;
    const osc = this.ctx.createOscillator();
    const osc2 = this.ctx.createOscillator();
    const g = this.ctx.createGain();
    osc.type = 'sawtooth';
    osc2.type = 'sawtooth';
    osc.frequency.value = 340 + Math.random() * 40;
    osc2.frequency.value = 425 + Math.random() * 40;
    const filter = this.ctx.createBiquadFilter();
    filter.type = 'lowpass';
    filter.frequency.value = 950;
    g.gain.setValueAtTime(0, now);
    g.gain.linearRampToValueAtTime(vol, now + 0.02);
    g.gain.setValueAtTime(vol, now + 0.24);
    g.gain.exponentialRampToValueAtTime(0.001, now + 0.34);
    osc.connect(filter);
    osc2.connect(filter);
    filter.connect(g);
    g.connect(this.masterGain);
    osc.start(now);
    osc2.start(now);
    osc.stop(now + 0.36);
    osc2.stop(now + 0.36);
  }

  public playThunder(): void {
    if (!this.enabled || !this.ctx || !this.masterGain) return;
    const now = this.ctx.currentTime;
    const osc = this.ctx.createOscillator();
    const g = this.ctx.createGain();
    osc.type = 'sawtooth';
    osc.frequency.setValueAtTime(58, now);
    osc.frequency.exponentialRampToValueAtTime(28, now + 1.8);
    const filter = this.ctx.createBiquadFilter();
    filter.type = 'lowpass';
    filter.frequency.value = 110;
    g.gain.setValueAtTime(0.001, now);
    g.gain.linearRampToValueAtTime(0.32, now + 0.14);
    g.gain.exponentialRampToValueAtTime(0.001, now + 2.2);
    osc.connect(filter);
    filter.connect(g);
    g.connect(this.masterGain);
    osc.start(now);
    osc.stop(now + 2.3);
  }

  public playDoorLatch(): void {
    if (!this.enabled || !this.ctx || !this.masterGain) return;
    const now = this.ctx.currentTime;
    const osc = this.ctx.createOscillator();
    const g = this.ctx.createGain();
    osc.type = 'triangle';
    osc.frequency.setValueAtTime(145, now);
    osc.frequency.exponentialRampToValueAtTime(52, now + 0.09);
    g.gain.setValueAtTime(0.16, now);
    g.gain.exponentialRampToValueAtTime(0.001, now + 0.11);
    osc.connect(g);
    g.connect(this.masterGain);
    osc.start(now);
    osc.stop(now + 0.12);
  }

  public playFareChime(): void {
    if (!this.enabled || !this.ctx || !this.masterGain) return;
    const now = this.ctx.currentTime;
    [523.25, 659.25, 783.99].forEach((freq, idx) => {
      if (!this.ctx || !this.masterGain) return;
      const osc = this.ctx.createOscillator();
      const g = this.ctx.createGain();
      osc.type = 'sine';
      osc.frequency.value = freq;
      const t = now + idx * 0.07;
      g.gain.setValueAtTime(0.001, t);
      g.gain.linearRampToValueAtTime(0.12, t + 0.02);
      g.gain.exponentialRampToValueAtTime(0.001, t + 0.35);
      osc.connect(g);
      g.connect(this.masterGain);
      osc.start(t);
      osc.stop(t + 0.38);
    });
  }

  public playCrash(distToCam: number): void {
    if (!this.enabled || !this.ctx || !this.masterGain || distToCam > 850) return;
    const vol = Math.max(0.05, (1 - distToCam / 850) * 0.25);
    const now = this.ctx.currentTime;
    const osc = this.ctx.createOscillator();
    const g = this.ctx.createGain();
    osc.type = 'square';
    osc.frequency.setValueAtTime(110, now);
    osc.frequency.exponentialRampToValueAtTime(34, now + 0.22);
    const filter = this.ctx.createBiquadFilter();
    filter.type = 'lowpass';
    filter.frequency.value = 340;
    g.gain.setValueAtTime(vol, now);
    g.gain.exponentialRampToValueAtTime(0.001, now + 0.26);
    osc.connect(filter);
    filter.connect(g);
    g.connect(this.masterGain);
    osc.start(now);
    osc.stop(now + 0.28);
  }
}
