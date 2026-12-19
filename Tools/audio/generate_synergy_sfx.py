#!/usr/bin/env python3
"""
Procedural Stylized Combat SFX Generator for Duck's Relic Synergy Rework (UE 5.9).
Zero external dependencies (stdlib math/random/struct/wave).

Matches Duck's existing audio pipeline sample rate (48 kHz 16-bit mono PCM WAV,
matching Tools/audio/generate_duck_sfx.py, generate_spell_sfx.py, generate_enemy_sfx.py)
with peak normalization to -3.0 dBFS, DC-offset removal, smooth anti-click envelopes,
and zero NaN/clipping.

Outputs into AssetsStaging/Audio/:
  - SFX_EnergyWaveSlash.wav  (0.38s)
  - SFX_LightningArc.wav     (0.32s)
  - SFX_FrostShatter.wav     (0.42s)
  - SFX_FireBurst.wav        (0.45s)
  - SFX_SynergyTrigger.wav   (0.36s)
"""

import math
import os
import random
import struct
import wave

SAMPLE_RATE = 48000
TARGET_PEAK_DBFS = -3.0
TARGET_PEAK_LINEAR = 10.0 ** (TARGET_PEAK_DBFS / 20.0)  # ~0.707946

PROJECT_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT_DIR = os.path.join(PROJECT_ROOT, "AssetsStaging", "Audio")
os.makedirs(OUT_DIR, exist_ok=True)


def add_early_reflections(samples, taps):
    """Apply subtle short early-reflection taps for polished combat spatial sheen."""
    out = list(samples)
    n = len(out)
    for delay_s, gain in taps:
        offset = int(delay_s * SAMPLE_RATE)
        for i in range(offset, n):
            out[i] += samples[i - offset] * gain
    return out


def apply_edge_fades(samples, fade_in_s=0.002, fade_out_s=0.035):
    """Apply smooth raised-cosine anti-click fade-in and fade-out."""
    n = len(samples)
    fi = min(n, max(1, int(fade_in_s * SAMPLE_RATE)))
    fo = min(n, max(1, int(fade_out_s * SAMPLE_RATE)))
    for i in range(fi):
        g = 0.5 - 0.5 * math.cos(math.pi * i / fi)
        samples[i] *= g
    for i in range(fo):
        g = 0.5 - 0.5 * math.cos(math.pi * i / fo)
        samples[n - 1 - i] *= g
    return samples


def write_wav_normalized(name: str, samples: list[float]):
    """Remove DC offset, normalize peak to -3.0 dBFS, verify finite, and write 16-bit mono PCM WAV."""
    n = len(samples)
    assert n > 0, f"{name}: empty sample buffer"
    for s in samples:
        if not math.isfinite(s):
            raise ValueError(f"{name}: non-finite sample encountered")

    mean = sum(samples) / n
    centered = [s - mean for s in samples]
    # Re-pin exact zero endpoints after DC removal
    apply_edge_fades(centered, fade_in_s=0.001, fade_out_s=0.004)

    peak = max((abs(s) for s in centered), default=0.0)
    scale = (TARGET_PEAK_LINEAR / peak) if peak > 1e-9 else 1.0

    path = os.path.join(OUT_DIR, f"{name}.wav")
    frames = bytearray(n * 2)
    for i, s in enumerate(centered):
        val = max(-0.9999, min(0.9999, s * scale))
        struct.pack_into("<h", frames, i * 2, int(round(val * 32767)))

    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SAMPLE_RATE)
        wf.writeframes(bytes(frames))

    return path


def gen_energy_wave_slash():
    """
    SFX_EnergyWaveSlash.wav (~0.38s):
    Resonant blade-air whoosh + crystalline harmonic shimmer (reads cleanly as a traveling energy slash).
    """
    dur = 0.38
    n = int(SAMPLE_RATE * dur)
    rng = random.Random("EnergyWaveSlash_v1")
    samples = []

    blade_phase = 0.0
    sub_phase = 0.0
    lp_body = 0.0
    lp_air = 0.0
    hp_prev = 0.0

    for i in range(n):
        t = i / SAMPLE_RATE
        u = t / dur

        # 1. Sweeping resonant blade-air whoosh (bandpass noise sweeping bright -> airy)
        noise = rng.uniform(-1.0, 1.0)
        cutoff = 0.07 + 0.48 * math.sin(math.pi * min(1.0, u * 1.15)) * math.exp(-t * 3.8)
        lp_air += cutoff * (noise - lp_air)
        lp_body += 0.035 * (noise - lp_body)
        whoosh_band = lp_air - lp_body
        whoosh_env = (1.0 - math.exp(-t * 95.0)) * math.exp(-t * 6.8)

        # 2. Cutting steel/energy Doppler blade sweep (960 Hz -> 290 Hz)
        f_blade = 290.0 + 670.0 * math.exp(-t * 11.5)
        blade_phase += math.tau * f_blade / SAMPLE_RATE
        blade_tone = (
            0.52 * math.sin(blade_phase)
            + 0.28 * math.sin(2.01 * blade_phase)
            + 0.14 * math.sin(3.03 * blade_phase)
        ) * math.exp(-t * 8.5) * (1.0 - math.exp(-t * 140.0))

        # 3. Crisp cutting edge onset snap
        hp_snap = noise - hp_prev
        hp_prev = noise
        edge_snap = hp_snap * math.exp(-t * 85.0) * 0.42

        # 4. Brief weighty air-slice sub body
        f_sub = 135.0 * math.exp(-t * 14.0) + 62.0
        sub_phase += math.tau * f_sub / SAMPLE_RATE
        sub_body = math.sin(sub_phase) * math.exp(-t * 18.0) * 0.30

        # 5. Crystalline harmonic shimmer tail (E6 / B6 / E7 / G#7 detuned beating sheen)
        shimmer_env = (1.0 - math.exp(-t * 55.0)) * math.exp(-t * 6.2)
        shimmer = (
            0.34 * math.sin(math.tau * 1318.51 * t)
            + 0.24 * math.sin(math.tau * 1323.20 * t)
            + 0.22 * math.sin(math.tau * 1975.53 * t) * math.exp(-t * 2.5)
            + 0.16 * math.sin(math.tau * 2637.02 * t) * math.exp(-t * 4.5)
            + 0.10 * math.sin(math.tau * 3322.44 * t) * math.exp(-t * 7.0)
        ) * shimmer_env

        val = (
            1.25 * whoosh_band * whoosh_env
            + 0.56 * blade_tone
            + edge_snap
            + sub_body
            + 0.46 * shimmer
        )
        samples.append(math.tanh(1.15 * val))

    samples = add_early_reflections(samples, ((0.019, 0.16), (0.037, -0.10), (0.061, 0.06)))
    apply_edge_fades(samples, fade_in_s=0.002, fade_out_s=0.040)
    return write_wav_normalized("SFX_EnergyWaveSlash", samples)


def gen_lightning_arc():
    """
    SFX_LightningArc.wav (~0.32s):
    Sharp electric snap + crackling high-frequency discharge + brief sub thump.
    """
    dur = 0.32
    n = int(SAMPLE_RATE * dur)
    rng = random.Random("LightningArc_v1")

    # Deterministic crackle micro-discharges distributed across the arc lifetime
    zaps = []
    for k in range(20):
        # Cluster tighter near the initial bolt, sparser crackling tail
        onset = 0.003 + (k / 20.0) ** 1.45 * 0.245 + rng.uniform(-0.002, 0.003)
        onset = max(0.001, onset)
        freq = rng.uniform(2200.0, 6400.0)
        amp = rng.uniform(0.45, 1.0) * math.exp(-onset * 5.0)
        zaps.append((onset, freq, amp))

    samples = []
    sub_phase = 0.0
    buzz_phase = 0.0
    prev_noise = 0.0
    lp_sizzle = 0.0

    for i in range(n):
        t = i / SAMPLE_RATE
        noise = rng.uniform(-1.0, 1.0)
        hp_noise = noise - prev_noise
        prev_noise = noise

        # 1. Sharp instantaneous electric whip-snap at t=0
        snap = (0.75 * hp_noise + 0.35 * noise) * math.exp(-t * 90.0)

        # 2. High-voltage plasma buzz (jagged FM harmonic arc)
        f_buzz = 185.0 + 95.0 * math.sin(math.tau * 37.0 * t)
        buzz_phase += math.tau * f_buzz / SAMPLE_RATE
        fm_mod = 3.2 * math.sin(math.tau * 1140.0 * t) * math.exp(-t * 10.0)
        plasma = math.sin(buzz_phase + fm_mod) + 0.55 * math.sin(3.0 * buzz_phase + 1.5 * fm_mod)
        # Jagged gating envelope
        gate = 0.55 + 0.45 * math.sin(math.tau * 62.0 * t + 1.3 * math.sin(math.tau * 19.0 * t))
        plasma *= gate * math.exp(-t * 11.0) * (1.0 - math.exp(-t * 260.0))

        # 3. High-frequency electric sizzle
        lp_sizzle += 0.38 * (hp_noise - lp_sizzle)
        sizzle = (hp_noise - 0.5 * lp_sizzle) * math.exp(-t * 12.5) * (0.6 + 0.4 * gate)

        # 4. Crisp crackling discharge sparks
        crackle = 0.0
        for onset, freq, amp in zaps:
            age = t - onset
            if 0.0 < age < 0.018:
                zap_env = math.exp(-age * 240.0)
                crackle += amp * (0.65 * math.sin(math.tau * freq * age) + 0.55 * hp_noise) * zap_env

        # 5. Brief punchy sub thunder thump
        f_sub = 52.0 + 125.0 * math.exp(-t * 32.0)
        sub_phase += math.tau * f_sub / SAMPLE_RATE
        thump = math.sin(sub_phase) * math.exp(-t * 22.0) * (1.0 - math.exp(-t * 180.0))

        val = (
            1.10 * snap
            + 0.48 * plasma
            + 0.52 * sizzle
            + 0.55 * crackle
            + 0.72 * thump
        )
        samples.append(math.tanh(1.35 * val))

    samples = add_early_reflections(samples, ((0.014, 0.14), (0.029, -0.09)))
    apply_edge_fades(samples, fade_in_s=0.001, fade_out_s=0.036)
    return write_wav_normalized("SFX_LightningArc", samples)


def gen_frost_shatter():
    """
    SFX_FrostShatter.wav (~0.42s):
    High crystalline ice chime + crisp shattering glass/ice transients + airy cold tail.
    """
    dur = 0.42
    n = int(SAMPLE_RATE * dur)
    rng = random.Random("FrostShatter_v1")

    # 26 crystalline ice shard fracture transients
    shards = []
    for k in range(26):
        # Burst of fractures right at onset followed by tumbling frost crystals
        onset = 0.002 + (k / 26.0) ** 1.75 * 0.27 + rng.uniform(0.0, 0.008)
        f1 = rng.uniform(2300.0, 6800.0)
        f2 = f1 * rng.uniform(1.41, 1.73)  # Glassy inharmonic ratio
        amp = rng.uniform(0.35, 1.0) * math.exp(-onset * 4.5)
        decay = rng.uniform(65.0, 150.0)
        shards.append((onset, f1, f2, amp, decay))

    # Bright crystalline ice chime partials (G6 / D7 / G#7-crystalline overtones)
    chime_partials = [
        (1567.98, 0.42, 7.2),
        (1572.40, 0.24, 7.6),
        (2349.32, 0.34, 8.8),
        (3322.44, 0.26, 11.0),
        (4434.92, 0.18, 14.5),
        (5587.65, 0.12, 18.0),
    ]

    samples = []
    crack_phase = 0.0
    prev_noise = 0.0
    lp_cold = 0.0
    lp_cold_lo = 0.0

    for i in range(n):
        t = i / SAMPLE_RATE
        noise = rng.uniform(-1.0, 1.0)
        hp_noise = noise - prev_noise
        prev_noise = noise

        # 1. Brittle ice-core fracture crack at onset
        f_crack = 175.0 + 360.0 * math.exp(-t * 55.0)
        crack_phase += math.tau * f_crack / SAMPLE_RATE
        crack = (0.55 * math.sin(crack_phase) + 0.70 * hp_noise) * math.exp(-t * 55.0)

        # 2. High crystalline ice chime
        chime_atk = 1.0 - math.exp(-t * 220.0)
        chime = 0.0
        for freq, gain, dec in chime_partials:
            chime += gain * math.sin(math.tau * freq * t) * math.exp(-t * dec)
        chime *= chime_atk

        # 3. Crisp shattering glass/ice shard transients
        shatter = 0.0
        for onset, f1, f2, amp, dec in shards:
            age = t - onset
            if 0.0 < age < 0.065:
                s_env = math.exp(-age * dec) * min(1.0, age / 0.0008)
                ping = 0.65 * math.sin(math.tau * f1 * age) + 0.35 * math.sin(math.tau * f2 * age)
                click = 0.30 * hp_noise * math.exp(-age * 280.0)
                shatter += amp * (ping + click) * s_env

        # 4. Airy cold frost-mist tail (high-passed shimmering cold wind)
        lp_cold += 0.55 * (hp_noise - lp_cold)
        lp_cold_lo += 0.14 * (noise - lp_cold_lo)
        cold_air = (lp_cold - 0.35 * lp_cold_lo) * (1.0 - math.exp(-t * 28.0)) * math.exp(-t * 5.8)

        val = (
            0.78 * crack
            + 0.62 * chime
            + 0.44 * shatter
            + 0.48 * cold_air
        )
        samples.append(math.tanh(1.05 * val))

    samples = add_early_reflections(samples, ((0.021, 0.17), (0.043, -0.11), (0.074, 0.07)))
    apply_edge_fades(samples, fade_in_s=0.0015, fade_out_s=0.048)
    return write_wav_normalized("SFX_FrostShatter", samples)


def gen_fire_burst():
    """
    SFX_FireBurst.wav (~0.45s):
    Warm deep ignition whoosh + punchy ember crackle burst.
    """
    dur = 0.45
    n = int(SAMPLE_RATE * dur)
    rng = random.Random("FireBurst_v1")

    # 30 punchy popping ember crackles
    embers = []
    for k in range(30):
        onset = 0.012 + (k / 30.0) ** 1.15 * 0.36 + rng.uniform(-0.004, 0.006)
        onset = max(0.006, onset)
        freq = rng.uniform(850.0, 3900.0)
        amp = rng.uniform(0.35, 1.0) * math.exp(-onset * 2.6)
        embers.append((onset, freq, amp))

    samples = []
    boom_phase = 0.0
    lp_sub = 0.0
    lp_mid = 0.0
    lp_hi = 0.0
    prev_noise = 0.0

    for i in range(n):
        t = i / SAMPLE_RATE
        noise = rng.uniform(-1.0, 1.0)
        hp_noise = noise - prev_noise
        prev_noise = noise

        # 1. Warm deep ignition punch (142 Hz -> 42 Hz, rich warm saturation)
        f_boom = 42.0 + 100.0 * math.exp(-t * 16.0)
        boom_phase += math.tau * f_boom / SAMPLE_RATE
        boom = (
            0.85 * math.sin(boom_phase)
            + 0.30 * math.sin(2.0 * boom_phase)
        ) * math.exp(-t * 7.8) * (1.0 - math.exp(-t * 110.0))

        # 2. Warm expanding flame whoosh (layered low rumble + sweeping mid flame roar)
        lp_sub += 0.025 * (noise - lp_sub)
        flame_cut = 0.06 + 0.28 * math.exp(-t * 9.5) * (1.0 - math.exp(-t * 75.0))
        lp_mid += flame_cut * (noise - lp_mid)
        lp_hi += 0.45 * (noise - lp_hi)

        flame_env = (1.0 - math.exp(-t * 65.0)) * math.exp(-t * 5.4)
        whoosh = (1.65 * lp_sub + 1.45 * (lp_mid - lp_sub) + 0.28 * (lp_hi - lp_mid)) * flame_env

        # 3. Initial ignition flare hiss
        flare = (lp_hi - lp_mid) * math.exp(-t * 28.0) * 0.65

        # 4. Punchy ember crackle burst
        crackle = 0.0
        for onset, freq, amp in embers:
            age = t - onset
            if 0.0 < age < 0.024:
                e_env = math.exp(-age * 175.0)
                pop = 0.55 * math.sin(math.tau * freq * age) + 0.65 * hp_noise * math.exp(-age * 240.0)
                crackle += amp * pop * e_env

        val = (
            0.92 * boom
            + 1.15 * whoosh
            + flare
            + 0.52 * crackle
        )
        samples.append(math.tanh(1.25 * val))

    samples = add_early_reflections(samples, ((0.024, 0.14), (0.049, -0.09), (0.078, 0.05)))
    apply_edge_fades(samples, fade_in_s=0.002, fade_out_s=0.055)
    return write_wav_normalized("SFX_FireBurst", samples)


def gen_synergy_trigger():
    """
    SFX_SynergyTrigger.wav (~0.36s):
    Distinct bright arcane chime / rising fifth resonance (clear audio cue when
    an elemental reaction or orbital launch triggers).
    """
    dur = 0.36
    n = int(SAMPLE_RATE * dur)
    rng = random.Random("SynergyTrigger_v1")

    # Rising fifth arcane bloom: D5 (587.33 Hz) -> A5 (880.00 Hz) + crystalline D6/A6 crown
    notes = [
        # (onset_s, freq_hz, gain, decay_rate)
        (0.000,  587.33, 0.62, 10.5),  # Root D5
        (0.000, 1174.66, 0.22, 13.5),  # D6 overtone shimmer
        (0.052,  880.00, 0.82,  8.5),  # Rising Perfect Fifth A5 (hero voice!)
        (0.052,  883.10, 0.24,  9.2),  # Subtle chorus detune for arcane shimmer
        (0.052, 1760.00, 0.32, 11.5),  # A6 bright harmonic crown
        (0.092, 1174.66, 0.42,  9.5),  # D6 airy resolve
        (0.092, 2637.02, 0.16, 15.0),  # High sparkle E7 (ninth sheen)
    ]

    samples = []
    lp_air = 0.0
    prev_noise = 0.0

    for i in range(n):
        t = i / SAMPLE_RATE

        # 1. Arcane bell resonance voices
        chime = 0.0
        for onset, freq, gain, dec in notes:
            age = t - onset
            if age >= 0.0:
                atk = 1.0 - math.exp(-age * 280.0)
                env = atk * math.exp(-age * dec)
                # Warm bright bell spectrum (pure fundamental + airy 2x + light 3x strike)
                tone = (
                    0.72 * math.sin(math.tau * freq * age)
                    + 0.20 * math.sin(math.tau * 2.0 * freq * age) * math.exp(-age * 4.0)
                    + 0.08 * math.sin(math.tau * 3.005 * freq * age) * math.exp(-age * 16.0)
                )
                chime += gain * tone * env

        # 2. Delicate rising arcane air shimmer underneath the fifth leap
        noise = rng.uniform(-1.0, 1.0)
        hp_noise = noise - prev_noise
        prev_noise = noise
        lp_air += 0.32 * (hp_noise - lp_air)
        air_env = math.sin(math.pi * min(1.0, t / 0.22)) * math.exp(-t * 6.5) if t < 0.22 else 0.0
        arcane_air = 0.22 * lp_air * air_env

        # 3. Subtle warm low fifth anchor pulse at onset for combat clarity
        anchor = 0.18 * math.sin(math.tau * 293.66 * t) * math.exp(-t * 18.0) * (1.0 - math.exp(-t * 160.0))

        val = chime + arcane_air + anchor
        samples.append(math.tanh(0.95 * val))

    samples = add_early_reflections(samples, ((0.022, 0.18), (0.044, -0.11), (0.069, 0.07)))
    apply_edge_fades(samples, fade_in_s=0.0015, fade_out_s=0.045)
    return write_wav_normalized("SFX_SynergyTrigger", samples)


def verify_wavs(paths):
    print("\n=== WAV VERIFICATION ===")
    for path in paths:
        assert os.path.isfile(path), f"Missing WAV: {path}"
        size_bytes = os.path.getsize(path)
        assert size_bytes > 44, f"Empty WAV: {path}"
        with wave.open(path, "rb") as wf:
            ch = wf.getnchannels()
            sw = wf.getsampwidth()
            sr = wf.getframerate()
            nf = wf.getnframes()
            raw = wf.readframes(nf)
        assert ch == 1, f"{path}: expected mono, got {ch}"
        assert sw == 2, f"{path}: expected 16-bit, got {sw * 8}-bit"
        assert sr == SAMPLE_RATE, f"{path}: expected {SAMPLE_RATE} Hz, got {sr} Hz"
        assert len(raw) == nf * 2

        ints = struct.unpack(f"<{nf}h", raw)
        floats = [v / 32767.0 for v in ints]
        peak_int = max(abs(v) for v in ints)
        peak_lin = peak_int / 32767.0
        peak_db = 20.0 * math.log10(peak_lin) if peak_lin > 0 else -float("inf")
        rms_lin = math.sqrt(sum(x * x for x in floats) / nf)
        rms_db = 20.0 * math.log10(rms_lin) if rms_lin > 0 else -float("inf")
        clipped = sum(1 for v in ints if abs(v) >= 32767)
        dur = nf / sr

        print(
            f"[VERIFY] {os.path.basename(path):26s} | "
            f"{dur:.3f}s | {sr} Hz {sw*8}-bit mono | "
            f"peak={peak_db:+.2f} dBFS ({peak_int}/32767) | "
            f"rms={rms_db:+.2f} dBFS | clipped={clipped} | {size_bytes} bytes"
        )
        assert clipped == 0, f"{path}: clipping detected ({clipped} samples)"
        assert -3.5 <= peak_db <= -2.5, f"{path}: peak {peak_db:.2f} dBFS outside [-3.5, -2.5]"
    print("=== ALL 5 WAV VERIFICATION CHECKS PASSED ===")


def main():
    paths = [
        gen_energy_wave_slash(),
        gen_lightning_arc(),
        gen_frost_shatter(),
        gen_fire_burst(),
        gen_synergy_trigger(),
    ]
    verify_wavs(paths)


if __name__ == "__main__":
    main()
