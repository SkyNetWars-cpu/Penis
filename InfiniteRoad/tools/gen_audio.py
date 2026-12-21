#!/usr/bin/env python3
"""Deterministic PCM16 mono 22050 Hz WAV synthesizer for Infinite Road (PSP).
Zero external dependencies (stdlib only). Generates compact, loop-seamless assets
sized to fit comfortably inside PSP Street's 32 MB RAM budget.
"""
import math
import os
import random
import struct
import wave

SR = 22050
OUT_DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "audio")


def write_wav(name: str, samples: list[float]) -> int:
    os.makedirs(OUT_DIR, exist_ok=True)
    path = os.path.join(OUT_DIR, name)
    peak = max((abs(s) for s in samples), default=1.0)
    scale = 0.88 / peak if peak > 1e-6 else 1.0
    pcm = bytearray()
    for s in samples:
        v = int(max(-32767.0, min(32767.0, s * scale * 32767.0)))
        pcm.extend(struct.pack("<h", v))
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(bytes(pcm))
    return os.path.getsize(path)


def loop_fade(samples: list[float], fade_len: int = 440) -> list[float]:
    n = len(samples)
    if n < fade_len * 2:
        return samples
    out = list(samples)
    for i in range(fade_len):
        t = i / fade_len
        out[i] = samples[i] * t + samples[n - fade_len + i] * (1.0 - t)
    return out[: n - fade_len]


def gen_engine_idle():
    n = int(SR * 2.0)
    rng = random.Random(11)
    out = []
    for i in range(n):
        t = i / SR
        p = 0.0
        for h, amp in [(28.0, 0.55), (56.0, 0.35), (84.0, 0.18), (112.0, 0.10)]:
            p += math.sin(2.0 * math.pi * h * t) * amp
        chug = 0.72 + 0.28 * math.sin(2.0 * math.pi * 14.0 * t)
        out.append(p * chug + rng.uniform(-0.08, 0.08))
    return loop_fade(out)


def gen_engine_rev():
    n = int(SR * 1.5)
    rng = random.Random(22)
    out = []
    lp = 0.0
    for i in range(n):
        t = i / SR
        s = 0.0
        for h, amp in [(55.0, 0.50), (110.0, 0.38), (165.0, 0.24), (220.0, 0.16), (330.0, 0.08)]:
            s += math.sin(2.0 * math.pi * h * t) * amp
        lp = lp * 0.85 + rng.uniform(-1.0, 1.0) * 0.15
        out.append(s * 0.85 + lp * 0.25)
    return loop_fade(out)


def gen_wind():
    n = int(SR * 2.2)
    rng = random.Random(33)
    b0 = b1 = 0.0
    out = []
    for i in range(n):
        x = rng.uniform(-1.0, 1.0)
        b0 = b0 * 0.94 + x * 0.06
        b1 = b1 * 0.86 + b0 * 0.14
        mod = 0.75 + 0.25 * math.sin(2.0 * math.pi * 0.5 * (i / SR))
        out.append(b1 * mod)
    return loop_fade(out)


def gen_rain():
    n = int(SR * 2.2)
    rng = random.Random(44)
    prev = 0.0
    out = []
    for i in range(n):
        w = rng.uniform(-1.0, 1.0)
        # Soft pink-ish rain hiss + gentle droplet pops
        val = (w - prev * 0.35) * 0.5
        prev = w
        if rng.random() < 0.004:
            val += rng.uniform(0.3, 0.7)
        out.append(val)
    return loop_fade(out)


def gen_thunder():
    n = int(SR * 2.8)
    rng = random.Random(55)
    lp1 = lp2 = 0.0
    out = []
    for i in range(n):
        t = i / SR
        env = math.exp(-t * 1.15) * min(1.0, t * 14.0)
        rumble = rng.uniform(-1.0, 1.0)
        lp1 = lp1 * 0.95 + rumble * 0.05
        lp2 = lp2 * 0.92 + lp1 * 0.08
        crack = math.exp(-t * 16.0) * rng.uniform(-0.8, 0.8) if t < 0.35 else 0.0
        out.append((lp2 * 4.5 + crack) * env)
    return out


def gen_tire():
    n = int(SR * 1.6)
    rng = random.Random(66)
    out = []
    lp = 0.0
    for i in range(n):
        t = i / SR
        squeal = math.sin(2.0 * math.pi * (820.0 + 45.0 * math.sin(2.0 * math.pi * 3.0 * t)) * t)
        lp = lp * 0.78 + rng.uniform(-1.0, 1.0) * 0.22
        out.append(squeal * 0.42 + lp * 0.48)
    return loop_fade(out)


def gen_horn():
    n = int(SR * 0.55)
    out = []
    for i in range(n):
        t = i / SR
        env = min(1.0, t * 38.0) * min(1.0, (0.55 - t) * 24.0)
        s = (math.sin(2.0 * math.pi * 415.0 * t) + 0.9 * math.sin(2.0 * math.pi * 520.0 * t))
        s += 0.22 * math.sin(2.0 * math.pi * 830.0 * t)
        out.append(s * env)
    return out


def gen_siren():
    n = int(SR * 2.0)
    phase = 0.0
    out = []
    for i in range(n):
        t = i / SR
        freq = 760.0 + 210.0 * math.sin(2.0 * math.pi * 1.0 * t)
        phase += 2.0 * math.pi * freq / SR
        out.append(math.sin(phase) * 0.8 + 0.2 * math.sin(phase * 2.0))
    return loop_fade(out)


def gen_passby():
    n = int(SR * 1.2)
    rng = random.Random(88)
    lp = 0.0
    out = []
    for i in range(n):
        t = i / SR
        center = 0.6
        d = (t - center) / 0.28
        env = math.exp(-d * d)
        lp = lp * 0.82 + rng.uniform(-1.0, 1.0) * 0.18
        hum = math.sin(2.0 * math.pi * (140.0 - 55.0 * (t / 1.2)) * t)
        out.append((lp * 1.6 + hum * 0.35) * env)
    return out


def gen_truck():
    n = int(SR * 0.48)
    rng = random.Random(99)
    lp = 0.0
    out = []
    for i in range(n):
        t = i / SR
        env = math.exp(-t * 9.5) * min(1.0, t * 50.0)
        lp = lp * 0.88 + rng.uniform(-1.0, 1.0) * 0.12
        thump = math.sin(2.0 * math.pi * (95.0 - 50.0 * t) * t)
        out.append((thump * 0.9 + lp * 0.8) * env)
    return out


def gen_chime():
    n = int(SR * 0.45)
    out = []
    for i in range(n):
        t = i / SR
        env = math.exp(-t * 7.0) * min(1.0, t * 65.0)
        f = 587.33 if t < 0.16 else 880.0
        out.append((math.sin(2.0 * math.pi * f * t) + 0.3 * math.sin(2.0 * math.pi * f * 2.0 * t)) * env)
    return out


def main():
    jobs = [
        ("engine_idle.wav", gen_engine_idle()),
        ("engine_rev.wav", gen_engine_rev()),
        ("wind.wav", gen_wind()),
        ("rain.wav", gen_rain()),
        ("thunder.wav", gen_thunder()),
        ("tire.wav", gen_tire()),
        ("horn.wav", gen_horn()),
        ("siren.wav", gen_siren()),
        ("passby.wav", gen_passby()),
        ("truck.wav", gen_truck()),
        ("chime.wav", gen_chime()),
    ]
    total = 0
    for name, data in jobs:
        sz = write_wav(name, data)
        total += sz
        print(f"generated {name}: {sz} bytes")
    print(f"TOTAL audio assets: {total} bytes ({total / 1024:.1f} KB)")


if __name__ == "__main__":
    main()
