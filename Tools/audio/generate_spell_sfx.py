#!/usr/bin/env python3
"""Render the five short, mono spell cues to AssetsStaging/Audio."""
from math import exp, sin, tau, tanh
from random import Random

from generate_duck_sfx import SAMPLE_RATE, write_wav


def render(name, note, air, ring, sweep, sparks, decay):
    rng = Random(name)
    duration = 0.52
    samples = []
    flecks = [(rng.uniform(0.009, 0.17), rng.uniform(960, 3500)) for _ in range(sparks)]
    low = high = body = 0.0
    impact = name == "RuneBreak"
    for i in range(int(SAMPLE_RATE * duration)):
        t = i / SAMPLE_RATE
        # A soft membrane strike underneath the rushing air.
        thump = sin(tau * (84 * t + 3.6 * (1 - exp(-t * 68)))) * exp(-t * 36)
        noise = rng.uniform(-1, 1)
        body += (noise - body) * 0.05
        low += (noise - low) * (0.12 + 0.36 * exp(-t * 12))
        high += (noise - high) * 0.72
        wind = air * (1.3 * body + low - body + 0.4 * (high - low))
        wind *= (1 - exp(-t * 120)) * exp(-t / decay)
        # A plucked string resolving into a quieter, slightly beating bell.
        phase = tau * note * (t + sweep * 0.04 * (1 - exp(-t * 25)))
        chime = sin(phase) * exp(-t * 16) + 0.46 * sin(phase * 1.502) * exp(-t * 11)
        chime += 0.23 * (sin(phase * 2.02) + sin(phase * 2.037)) * exp(-t * 13)
        chime += 0.28 * sin(phase * 3.73) * exp(-t * 44)
        dust = 0.0
        for onset, freq in flecks:
            age = t - onset
            if 0 < age < 0.07:
                dust += sin(tau * age * freq) * exp(-age * (75 if impact else 180))
        value = 0.58 * thump + wind + ring * chime + 0.17 * dust
        samples.append(tanh(value) * min(1, t / 0.002))

    # Closely spaced early reflections, with a clean release for rapid casts.
    output = samples.copy()
    for delay, gain in ((0.029, 0.15), (0.047, -0.11), (0.081, 0.07), (0.106, 0.05)):
        offset = int(delay * SAMPLE_RATE)
        for i in range(offset, len(output)):
            output[i] += samples[i - offset] * gain
    for i in range(int(0.055 * SAMPLE_RATE)):
        output[-1 - i] *= i / (0.055 * SAMPLE_RATE)
    write_wav("SFX_" + name, output)


if __name__ == "__main__":
    #                    Hz     air   ring   sweep  flecks  air decay
    render("RuneCast",   293.66, 0.89, 0.29,  0.32,  3,     0.058)
    render("EmberCast",  146.83, 1.50, 0.14,  0.60, 23,     0.085)
    render("GaleCast",   440.00, 1.09, 0.18, -0.16,  2,     0.073)
    render("ShadowCast", 174.61, 0.75, 0.36, -0.48,  6,     0.102)
    render("RuneBreak",  587.33, 1.22, 0.24,  0.03, 11,     0.035)
