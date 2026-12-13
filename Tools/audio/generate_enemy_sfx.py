#!/usr/bin/env python3
"""Render the enemy explosion sounds to AssetsStaging/Audio."""
from math import exp, sin, tau, tanh
from random import Random

from generate_duck_sfx import SAMPLE_RATE, write_wav


def render(name, duration, boom, boom_decay, air, air_decay, brightness, bells, bell_gain, bell_decay, debris):
    """boom: (start Hz, end Hz). bells: ringing partials in Hz. debris: number of late crackles."""
    rng = Random(name)
    chips = [(rng.uniform(0.04, duration * 0.62), rng.uniform(180, 900) * (1 + brightness), rng.uniform(0.3, 1.0)) for _ in range(debris)]
    samples = []
    phase = low = lower = 0.0
    for i in range(int(SAMPLE_RATE * duration)):
        t = i / SAMPLE_RATE
        # The body of the blast: a low tone that drops in pitch.
        phase += tau * (boom[1] + (boom[0] - boom[1]) * exp(-t * 17)) / SAMPLE_RATE
        value = 1.15 * tanh(1.6 * sin(phase)) * exp(-t / boom_decay)
        # Rushing air that darkens as it fades.
        noise = rng.uniform(-1, 1)
        low += (noise - low) * (0.05 + brightness * exp(-t * 13))
        lower += (low - lower) * 0.02
        value += air * 2.1 * (low - lower) * (exp(-t / air_decay) + 0.5 * exp(-t * 70))
        for n, freq in enumerate(bells):
            value += bell_gain * sin(tau * freq * t) * exp(-t / bell_decay * (1 + 0.35 * n)) * min(1, t / 0.006)
        for onset, freq, gain in chips:
            age = t - onset
            if 0 < age < 0.06:
                value += 0.34 * gain * (0.6 * sin(tau * age * freq) + 0.4 * rng.uniform(-1, 1)) * exp(-age * 95) * exp(-onset * 2.4)
        samples.append(tanh(0.9 * value) * min(1, t / 0.0015))

    fade = int(0.09 * SAMPLE_RATE)
    for i in range(fade):
        samples[-1 - i] *= i / fade
    write_wav("SFX_" + name, samples)


if __name__ == "__main__":
    # Hex Weaver: a heavy, sour arcane eruption.
    render("HexBlast", 0.95, (150, 44), 0.20, 1.0, 0.15, 0.34, (207.65, 293.66, 440.0), 0.15, 0.24, 14)
    # Moonsilk Moth: lighter, a shimmering glassy burst.
    render("MoonBlast", 0.85, (210, 78), 0.11, 0.75, 0.11, 0.55, (659.25, 987.77, 1318.5, 1760.0), 0.13, 0.22, 9)
    # Stone Sentinel: a ground slam with rubble.
    render("StoneSlam", 0.90, (110, 36), 0.24, 1.15, 0.12, 0.16, (), 0.0, 0.1, 34)
