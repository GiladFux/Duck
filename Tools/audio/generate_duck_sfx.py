#!/usr/bin/env python3
"""
Procedural Stylized SFX Generator for Duck (UE 5.9).
Zero external dependencies (stdlib math/random/struct/wave).
Outputs 48 kHz 16-bit mono WAV files into AssetsStaging/Audio/.
"""
import math
import os
import random
import struct
import wave

SAMPLE_RATE = 48000
PROJECT_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT_DIR = os.path.join(PROJECT_ROOT, "AssetsStaging", "Audio")
os.makedirs(OUT_DIR, exist_ok=True)


def write_wav(name: str, samples: list[float]):
    peak = max((abs(s) for s in samples), default=1.0)
    scale = 0.90 / peak if peak > 1e-6 else 1.0
    path = os.path.join(OUT_DIR, f"{name}.wav")
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SAMPLE_RATE)
        frames = bytearray()
        for s in samples:
            val = max(-1.0, min(1.0, s * scale))
            frames.extend(struct.pack("<h", int(val * 32767)))
        wf.writeframes(bytes(frames))
    print(f"[DuckSFX] Wrote {path} ({len(samples)/SAMPLE_RATE:.2f}s)")


def env_ad(t: float, dur: float, attack: float = 0.008) -> float:
    if t < attack:
        return t / max(attack, 1e-5)
    rem = max(0.0, 1.0 - (t - attack) / max(dur - attack, 1e-5))
    return rem * rem


def gen_duck_quack():
    dur = 0.24
    n = int(SAMPLE_RATE * dur)
    out = []
    phase = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        # Nasal formant sweep characteristic of a stylized cartoon duck quack
        f0 = 330.0 + 180.0 * math.sin(math.pi * min(1.0, t / 0.14)) - 110.0 * (t / dur)
        phase += 2.0 * math.pi * f0 / SAMPLE_RATE
        # Rich odd/even nasal harmonics
        sig = (
            0.55 * math.sin(phase)
            + 0.40 * math.sin(2.0 * phase)
            + 0.35 * math.sin(3.0 * phase)
            + 0.22 * math.sin(5.0 * phase)
        )
        # Mild waveshaper for quack rasp
        sig = math.tanh(sig * 1.45)
        out.append(sig * env_ad(t, dur, 0.015))
    write_wav("SFX_DuckQuack", out)


def gen_attack_swing():
    dur = 0.16
    n = int(SAMPLE_RATE * dur)
    rng = random.Random(42)
    out = []
    lp = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        alpha = 0.08 + 0.35 * math.sin(math.pi * t / dur)
        lp = lp + alpha * (rng.uniform(-1.0, 1.0) - lp)
        tone = 0.25 * math.sin(2.0 * math.pi * (420.0 - 240.0 * (t / dur)) * t)
        out.append((lp * 0.9 + tone) * env_ad(t, dur, 0.02))
    write_wav("SFX_AttackSwing", out)


def gen_hit_impact():
    dur = 0.14
    n = int(SAMPLE_RATE * dur)
    rng = random.Random(7)
    out = []
    phase = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        f = 190.0 * math.exp(-t * 18.0) + 55.0
        phase += 2.0 * math.pi * f / SAMPLE_RATE
        punch = math.sin(phase)
        snap = rng.uniform(-1.0, 1.0) * math.exp(-t * 45.0)
        out.append((0.75 * punch + 0.55 * snap) * env_ad(t, dur, 0.002))
    write_wav("SFX_HitImpact", out)


def gen_crit_impact():
    dur = 0.34
    n = int(SAMPLE_RATE * dur)
    rng = random.Random(99)
    out = []
    phase = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        f = 240.0 * math.exp(-t * 14.0) + 60.0
        phase += 2.0 * math.pi * f / SAMPLE_RATE
        punch = math.sin(phase) * math.exp(-t * 9.0)
        spark = (
            0.45 * math.sin(2.0 * math.pi * 1046.5 * t)
            + 0.35 * math.sin(2.0 * math.pi * 1567.98 * t)
            + 0.25 * math.sin(2.0 * math.pi * 2093.0 * t)
        ) * math.exp(-t * 7.5)
        crack = rng.uniform(-1.0, 1.0) * math.exp(-t * 50.0)
        out.append((0.7 * punch + 0.55 * spark + 0.5 * crack) * env_ad(t, dur, 0.002))
    write_wav("SFX_CritImpact", out)


def gen_dash_whoosh():
    dur = 0.22
    n = int(SAMPLE_RATE * dur)
    rng = random.Random(13)
    out = []
    lp = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        u = t / dur
        alpha = 0.05 + 0.45 * math.sin(math.pi * u)
        lp = lp + alpha * (rng.uniform(-1.0, 1.0) - lp)
        swoosh = math.sin(2.0 * math.pi * (280.0 + 360.0 * (1.0 - u)) * t) * 0.25
        out.append((lp + swoosh) * math.sin(math.pi * u))
    write_wav("SFX_DashWhoosh", out)


def gen_jump_pop():
    dur = 0.15
    n = int(SAMPLE_RATE * dur)
    out = []
    phase = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        f = 240.0 + 480.0 * (t / dur)
        phase += 2.0 * math.pi * f / SAMPLE_RATE
        out.append(math.sin(phase) * env_ad(t, dur, 0.004))
    write_wav("SFX_JumpPop", out)


def gen_chord_arpeggio(name: str, freqs: list[float], step: float = 0.075, tail: float = 0.45):
    dur = step * len(freqs) + tail
    n = int(SAMPLE_RATE * dur)
    out = [0.0] * n
    for idx, f in enumerate(freqs):
        start = int(idx * step * SAMPLE_RATE)
        for i in range(start, n):
            t = (i - start) / SAMPLE_RATE
            e = math.exp(-t * 5.2) * min(1.0, t / 0.008)
            sig = 0.65 * math.sin(2.0 * math.pi * f * t) + 0.25 * math.sin(4.0 * math.pi * f * t)
            out[i] += sig * e
    write_wav(name, out)


def gen_boss_telegraph():
    dur = 0.70
    n = int(SAMPLE_RATE * dur)
    out = []
    phase = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        u = t / dur
        f = 95.0 + 170.0 * (u * u)
        phase += 2.0 * math.pi * f / SAMPLE_RATE
        pulse = 0.65 + 0.35 * math.sin(2.0 * math.pi * (8.0 + 14.0 * u) * t)
        sig = math.tanh((math.sin(phase) + 0.5 * math.sin(2.0 * phase)) * 1.6)
        env = min(1.0, u * 4.0) * (1.0 - 0.15 * u)
        out.append(sig * pulse * env)
    write_wav("SFX_BossTelegraph", out)


def gen_pylon_shatter():
    dur = 0.55
    n = int(SAMPLE_RATE * dur)
    rng = random.Random(303)
    out = []
    for i in range(n):
        t = i / SAMPLE_RATE
        boom = math.sin(2.0 * math.pi * (120.0 * math.exp(-t * 5.0) + 40.0) * t) * math.exp(-t * 4.5)
        glass = (
            math.sin(2.0 * math.pi * 1760.0 * t)
            + math.sin(2.0 * math.pi * 2349.3 * t)
            + math.sin(2.0 * math.pi * 3135.9 * t)
        ) * 0.25 * math.exp(-t * 9.0)
        noise = rng.uniform(-1.0, 1.0) * math.exp(-t * 8.0) * 0.45
        out.append(boom * 0.8 + glass + noise)
    write_wav("SFX_PylonShatter", out)


def main():
    gen_duck_quack()
    gen_attack_swing()
    gen_hit_impact()
    gen_crit_impact()
    gen_dash_whoosh()
    gen_jump_pop()
    gen_chord_arpeggio("SFX_RelicPickup", [523.25, 659.25, 783.99, 1046.50], step=0.065, tail=0.45)
    gen_chord_arpeggio("SFX_ChestOpen", [392.00, 493.88, 587.33, 783.99], step=0.08, tail=0.40)
    gen_chord_arpeggio("SFX_ShrineActivate", [220.00, 261.63, 329.63, 415.30], step=0.09, tail=0.55)
    gen_chord_arpeggio("SFX_ReviveChime", [440.00, 554.37, 659.25, 880.00, 1108.73], step=0.07, tail=0.60)
    gen_boss_telegraph()
    gen_pylon_shatter()
    print(f"[DuckSFX] All SFX generated in {OUT_DIR}")


if __name__ == "__main__":
    main()
