import { useEffect, useRef, useState } from 'react';
import {
  Camera,
  CloudRain,
  FastForward,
  Pause,
  Play,
  SlidersHorizontal,
  Sparkles,
  Volume2,
  VolumeX,
  Wrench,
  X,
} from 'lucide-react';
import { CAMERA_MODE_LABELS } from './game/CameraSystem';
import { UPGRADE_CATALOG } from './game/EconomySystem';
import { GameEngine } from './game/GameEngine';
import { CameraMode, CitySnapshot, UpgradeKey } from './game/types';

const CAMERA_MODES: CameraMode[] = ['follow', 'overview', 'district', 'event', 'cinematic'];
const SPEED_OPTIONS = [1, 2, 4];

function formatMoney(v: number): string {
  return `${Math.round(v).toLocaleString('ru-RU')} ₽`;
}

export default function App() {
  const canvasRef = useRef<HTMLCanvasElement | null>(null);
  const engineRef = useRef<GameEngine | null>(null);
  const [snap, setSnap] = useState<CitySnapshot | null>(null);
  const [garageOpen, setGarageOpen] = useState(false);

  useEffect(() => {
    const canvas = canvasRef.current;
    if (!canvas) return;
    const engine = new GameEngine(canvas, (next) => {
      setSnap(next);
    });
    engineRef.current = engine;
    engine.start();
    return () => {
      engine.destroy();
      engineRef.current = null;
    };
  }, []);

  const getUpgradeCost = (key: UpgradeKey, lvl: number) => {
    const meta = UPGRADE_CATALOG.find((u) => u.key === key);
    if (!meta) return 9999;
    return Math.round(meta.baseCost * Math.pow(1.55, lvl - 1));
  };

  return (
    <div className="relative w-screen h-screen overflow-hidden bg-[#0b0f16] text-stone-100">
      {/* Live full-viewport 2.5D city canvas */}
      <canvas
        ref={canvasRef}
        className={`block w-full h-full cursor-grab active:cursor-grabbing ${
          snap?.pspRetro ? 'contrast-105 saturate-110' : ''
        }`}
      />

      {/* Subtle optional PSP mid-2000s handheld LCD scanline overlay */}
      {snap?.pspRetro && (
        <div className="pointer-events-none absolute inset-0 psp-lcd-overlay" />
      )}

      {/* Subtle top and bottom contrast scrims so unboxed HUD stays crisp */}
      <div className="pointer-events-none absolute inset-x-0 top-0 h-28 bg-gradient-to-b from-[#070a10]/80 via-[#070a10]/32 to-transparent" />
      <div className="pointer-events-none absolute inset-x-0 bottom-0 h-32 bg-gradient-to-t from-[#070a10]/82 via-[#070a10]/36 to-transparent" />

      {snap && (
        <>
          {/* Minimal Top-Left Header: City title + Clock + Weather + District */}
          <div className="pointer-events-none fixed top-4 left-5 flex flex-col gap-0.5 z-10">
            <div className="flex items-baseline gap-3">
              <h1
                className="text-xl font-bold tracking-wide text-stone-100 whitespace-nowrap"
                style={{ fontFamily: 'var(--font-display)' }}
              >
                AUTONOMOUS CITY
              </h1>
              <span
                className="text-lg font-semibold text-amber-400 tabular-nums whitespace-nowrap"
                style={{ fontFamily: 'var(--font-mono)' }}
              >
                {snap.timeFormatted}
              </span>
              <span className="text-xs font-medium text-stone-300 whitespace-nowrap">
                {snap.dayName} · {snap.phaseLabel}
              </span>
            </div>
            <div className="pointer-events-auto flex items-center gap-2 text-xs text-stone-300/90">
              <span>{snap.districtName}</span>
              <span aria-hidden="true">·</span>
              <button
                type="button"
                onClick={() => engineRef.current?.cycleWeather()}
                className="inline-flex items-center gap-1 text-stone-200 hover:text-amber-300 transition-colors cursor-pointer whitespace-nowrap"
                title="Сменить погоду"
              >
                <CloudRain className="w-3.5 h-3.5" />
                <span>{snap.weatherLabel}</span>
              </button>
              <span aria-hidden="true">·</span>
              <span className="tabular-nums text-stone-400">
                {snap.trafficCount} авто · {snap.pedestrianCount} пеш.
              </span>
            </div>
          </div>

          {/* Minimal Top-Right Strip: Balance, Speed, Fuel, Condition */}
          <div className="pointer-events-none fixed top-4 right-5 flex items-baseline gap-4 z-10 tabular-nums">
            <div className="text-right">
              <div className="text-[11px] text-stone-400 whitespace-nowrap">Скорость</div>
              <div
                className="text-base font-semibold text-stone-100 whitespace-nowrap"
                style={{ fontFamily: 'var(--font-mono)' }}
              >
                {snap.taxiSpeedKmh} <span className="text-xs font-normal text-stone-400">км/ч</span>
              </div>
            </div>
            <div className="text-right">
              <div className="text-[11px] text-stone-400 whitespace-nowrap">Топливо</div>
              <div
                className={`text-base font-semibold whitespace-nowrap ${
                  snap.taxiFuel < 25 ? 'text-amber-400' : 'text-stone-100'
                }`}
                style={{ fontFamily: 'var(--font-mono)' }}
              >
                {snap.taxiFuel}%
              </div>
            </div>
            <div className="text-right">
              <div className="text-[11px] text-stone-400 whitespace-nowrap">Кузов</div>
              <div
                className={`text-base font-semibold whitespace-nowrap ${
                  snap.taxiCondition < 55 ? 'text-rose-400' : 'text-stone-100'
                }`}
                style={{ fontFamily: 'var(--font-mono)' }}
              >
                {snap.taxiCondition}%
              </div>
            </div>
            <div className="text-right pl-2 border-l border-white/15">
              <div className="text-[11px] text-stone-400 whitespace-nowrap">Баланс</div>
              <div
                className="text-base font-semibold text-amber-400 whitespace-nowrap"
                style={{ fontFamily: 'var(--font-mono)' }}
              >
                {formatMoney(snap.balance)}
              </div>
            </div>
          </div>

          {/* Bottom-Left: Quiet Mission Status & Transient Event Feed */}
          <div className="pointer-events-none fixed bottom-4 left-5 z-10 flex flex-col gap-2 max-w-sm">
            {snap.notifications.length > 0 && (
              <div className="flex flex-col gap-1.5">
                {snap.notifications.map((n) => (
                  <div
                    key={n.id}
                    className={`transition-opacity duration-300 ${
                      n.tone === 'alert'
                        ? 'text-rose-300'
                        : n.tone === 'warning'
                          ? 'text-amber-300'
                          : n.tone === 'success'
                            ? 'text-emerald-300'
                            : 'text-sky-200'
                    }`}
                  >
                    <div className="text-xs font-semibold leading-snug drop-shadow">
                      {n.text}
                    </div>
                    {n.subtext && (
                      <div className="text-[11px] text-stone-300/85 leading-snug drop-shadow">
                        {n.subtext}
                      </div>
                    )}
                  </div>
                ))}
              </div>
            )}

            <div className="pt-1 border-t border-white/12">
              <div className="text-xs font-semibold text-amber-300 whitespace-nowrap truncate">
                {snap.missionLabel}
              </div>
              {snap.activeOrder && (
                <div className="text-[11px] text-stone-200/90 leading-snug mt-0.5">
                  {snap.activeOrder.name} · {snap.activeOrder.typeLabel} ·{' '}
                  <span className="tabular-nums font-mono text-stone-100">
                    ~{formatMoney(snap.activeOrder.estimatedFare)}
                  </span>
                  {snap.activeOrder.complaintTimer > 0 && snap.activeOrder.complaintText && (
                    <div className="text-amber-300 mt-0.5">{snap.activeOrder.complaintText}</div>
                  )}
                </div>
              )}
            </div>
          </div>

          {/* Bottom-Right: Minimal Observer Controls */}
          <div className="fixed bottom-4 right-5 z-20 flex items-center gap-1.5 flex-nowrap">
            {/* 5 Camera mode segmented buttons */}
            <div className="flex items-center gap-0.5 bg-[#0b0f16]/70 backdrop-blur-sm border border-white/12 rounded-md p-0.5">
              <Camera className="w-3.5 h-3.5 text-stone-400 mx-1.5 shrink-0" />
              {CAMERA_MODES.map((mode) => (
                <button
                  key={mode}
                  type="button"
                  onClick={() => engineRef.current?.setCameraMode(mode)}
                  className={`px-2 py-1 text-[11px] font-medium rounded transition-colors cursor-pointer whitespace-nowrap shrink-0 ${
                    snap.cameraMode === mode
                      ? 'bg-amber-500 text-stone-950'
                      : 'text-stone-300 hover:text-white hover:bg-white/10'
                  }`}
                >
                  {CAMERA_MODE_LABELS[mode]}
                </button>
              ))}
            </div>

            {/* Sim speed selector */}
            <div className="flex items-center gap-0.5 bg-[#0b0f16]/70 backdrop-blur-sm border border-white/12 rounded-md p-0.5">
              <FastForward className="w-3.5 h-3.5 text-stone-400 mx-1 shrink-0" />
              {SPEED_OPTIONS.map((sp) => (
                <button
                  key={sp}
                  type="button"
                  onClick={() => engineRef.current?.setSimSpeed(sp)}
                  className={`px-1.5 py-1 text-[11px] font-mono rounded transition-colors cursor-pointer whitespace-nowrap shrink-0 ${
                    snap.simSpeed === sp
                      ? 'bg-white/20 text-white'
                      : 'text-stone-400 hover:text-white'
                  }`}
                >
                  {sp}×
                </button>
              ))}
            </div>

            {/* Pause / Play */}
            <button
              type="button"
              onClick={() => engineRef.current?.togglePause()}
              className="p-1.5 bg-[#0b0f16]/70 backdrop-blur-sm border border-white/12 rounded-md text-stone-200 hover:text-amber-300 transition-colors cursor-pointer shrink-0"
              title={snap.paused ? 'Продолжить (Пробел)' : 'Пауза (Пробел)'}
            >
              {snap.paused ? <Play className="w-4 h-4" /> : <Pause className="w-4 h-4" />}
            </button>

            {/* Spatial Audio toggle */}
            <button
              type="button"
              onClick={() => engineRef.current?.toggleAudio()}
              className={`p-1.5 bg-[#0b0f16]/70 backdrop-blur-sm border border-white/12 rounded-md transition-colors cursor-pointer shrink-0 ${
                snap.audioEnabled ? 'text-amber-400' : 'text-stone-400 hover:text-white'
              }`}
              title="Звук города"
            >
              {snap.audioEnabled ? <Volume2 className="w-4 h-4" /> : <VolumeX className="w-4 h-4" />}
            </button>

            {/* Trigger spontaneous city event */}
            <button
              type="button"
              onClick={() => engineRef.current?.triggerManualEvent()}
              className="p-1.5 bg-[#0b0f16]/70 backdrop-blur-sm border border-white/12 rounded-md text-stone-300 hover:text-amber-300 transition-colors cursor-pointer shrink-0"
              title="Вызвать городское событие"
            >
              <Sparkles className="w-4 h-4" />
            </button>

            {/* PSP Retro LCD filter toggle */}
            <button
              type="button"
              onClick={() => engineRef.current?.togglePspRetro()}
              className={`px-2 py-1.5 text-[11px] font-mono bg-[#0b0f16]/70 backdrop-blur-sm border border-white/12 rounded-md transition-colors cursor-pointer whitespace-nowrap shrink-0 ${
                snap.pspRetro ? 'text-amber-400 border-amber-400/50' : 'text-stone-400 hover:text-white'
              }`}
              title="Режим ретро-экрана PSP"
            >
              PSP
            </button>

            {/* Taxi Garage / Upgrades drawer toggle */}
            <button
              type="button"
              onClick={() => setGarageOpen((v) => !v)}
              className={`inline-flex items-center gap-1.5 px-2.5 py-1.5 text-[11px] font-medium bg-[#0b0f16]/70 backdrop-blur-sm border rounded-md transition-colors cursor-pointer whitespace-nowrap shrink-0 ${
                garageOpen
                  ? 'border-amber-400/60 text-amber-300'
                  : 'border-white/12 text-stone-200 hover:text-amber-300'
              }`}
            >
              <Wrench className="w-3.5 h-3.5" />
              <span>Гараж</span>
            </button>
          </div>

          {/* Collapsible Right Garage & Upgrades Drawer */}
          {garageOpen && (
            <aside className="fixed top-20 right-5 bottom-16 w-72 bg-[#0d121b]/92 backdrop-blur-md border border-white/12 rounded-lg p-4 z-30 flex flex-col overflow-hidden">
              <div className="flex items-center justify-between pb-3 border-b border-white/10">
                <div className="flex items-center gap-2">
                  <SlidersHorizontal className="w-4 h-4 text-amber-400" />
                  <h2 className="text-sm font-semibold text-stone-100">Улучшения такси</h2>
                </div>
                <button
                  type="button"
                  onClick={() => setGarageOpen(false)}
                  className="text-stone-400 hover:text-white cursor-pointer p-1"
                  aria-label="Закрыть гараж"
                >
                  <X className="w-4 h-4" />
                </button>
              </div>

              <div className="py-2.5 text-xs text-stone-300 flex items-center justify-between border-b border-white/10 tabular-nums">
                <span>Поездок: {snap.completedTrips}</span>
                <span>Рейтинг: {snap.rating.toFixed(1)}</span>
                <span className="text-amber-400 font-mono">{formatMoney(snap.balance)}</span>
              </div>

              <div className="flex-1 overflow-y-auto py-2 divide-y divide-white/8">
                {UPGRADE_CATALOG.map((meta) => {
                  const lvl = snap.upgrades[meta.key];
                  const isMax = lvl >= meta.maxLevel;
                  const cost = getUpgradeCost(meta.key, lvl);
                  const canBuy = !isMax && snap.balance >= cost;
                  return (
                    <div key={meta.key} className="py-2.5 flex items-center justify-between gap-2">
                      <div className="min-w-0">
                        <div className="text-xs font-semibold text-stone-100 flex items-center gap-1.5">
                          <span className="truncate">{meta.label}</span>
                          <span className="text-[11px] font-mono text-stone-400">
                            {lvl}/{meta.maxLevel}
                          </span>
                        </div>
                        <div className="text-[11px] text-stone-400 leading-snug">{meta.desc}</div>
                      </div>
                      <button
                        type="button"
                        disabled={!canBuy}
                        onClick={() => engineRef.current?.buyUpgrade(meta.key)}
                        className={`px-2.5 py-1 text-[11px] font-mono rounded transition-colors whitespace-nowrap shrink-0 ${
                          isMax
                            ? 'text-stone-500 cursor-default'
                            : canBuy
                              ? 'bg-amber-500 text-stone-950 hover:bg-amber-400 cursor-pointer font-semibold'
                              : 'bg-white/5 text-stone-500 cursor-not-allowed'
                        }`}
                      >
                        {isMax ? 'Макс.' : formatMoney(cost)}
                      </button>
                    </div>
                  );
                })}
              </div>

              <div className="pt-2.5 border-t border-white/10 text-[11px] text-stone-400 flex items-center justify-between tabular-nums">
                <span>Камера: мышью / WASD</span>
                <span>{snap.fps} FPS</span>
              </div>
            </aside>
          )}
        </>
      )}
    </div>
  );
}
