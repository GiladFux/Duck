#!/usr/bin/env python3
"""Render hero, enemy and chest sounds to AssetsStaging/Audio.

Needs numpy. Blender's own Python has it, for example
  "C:/Program Files/Blender Foundation/Blender 5.2/5.2/python/bin/python.exe" Tools/audio/generate_combat_sfx.py [Name ...]
Import the result with Tools/unreal/import_critters.py.
"""
import sys
import wave
from pathlib import Path

import numpy as np

RATE = 48000
OUT = Path(__file__).resolve().parents[2] / "AssetsStaging/Audio"
SOUNDS = {}
LOOPS = set()


# --- Toolkit -----------------------------------------------------------------
class Mix:
    """A strip of tape. Every layer is added at its own time."""

    def __init__(self, name, seconds):
        self.rng = np.random.default_rng(sum(ord(c) * 31 ** (i % 7) for i, c in enumerate(name)))
        self.tape = np.zeros(int(seconds * RATE))

    def add(self, layer, at=0., gain=1.):
        start = int(at * RATE)
        layer = layer[:max(0, len(self.tape) - start)]
        self.tape[start:start + len(layer)] += gain * layer
        return self

    def noise(self, seconds):
        return self.rng.uniform(-1, 1, int(seconds * RATE))


def clock(seconds):
    return np.arange(int(seconds * RATE)) / RATE


def fall(seconds, decay, attack=.002):
    """Fast attack, exponential decay."""
    t = clock(seconds)
    return np.minimum(1, t / attack) * np.exp(-t / decay)


def swell(seconds, peak=.5, power=2.):
    """Rises until peak (a share of the length), then falls to nothing."""
    x = np.linspace(0, 1, int(seconds * RATE))
    return np.where(x < peak, x / peak, (1 - x) / (1 - peak)) ** power


def glide(seconds, start, end, bend=1.):
    """Frequencies between two pitches. A bend above 1 changes quickly at first."""
    x = 1 - (1 - np.linspace(0, 1, int(seconds * RATE))) ** bend
    return start * (end / start) ** x


def tone(freq, harmonics=(1.,)):
    phase = 2 * np.pi * np.cumsum(freq) / RATE
    return sum(g * np.sin(phase * (n + 1)) for n, g in enumerate(harmonics))


def band(x, low, high, slope=2.):
    """Keep what lies between two frequencies."""
    size = 1 << int(np.ceil(np.log2(len(x) + 4800)))
    f = np.maximum(np.fft.rfftfreq(size, 1 / RATE), 1.)
    shape = 1 / np.sqrt((1 + (low / f) ** (2 * slope)) * (1 + (f / high) ** (2 * slope)))
    return np.fft.irfft(np.fft.rfft(x, size) * shape, size)[:len(x)]


def moving_band(x, centre, width=.5):
    """A band whose centre follows a curve, in overlapping grains."""
    grain, hop = 2048, 512
    window = np.hanning(grain)
    padded = np.concatenate([np.zeros(grain), x, np.zeros(grain)])
    out = np.zeros_like(padded)
    f = np.maximum(np.fft.rfftfreq(grain, 1 / RATE), 1.)
    for start in range(0, len(padded) - grain, hop):
        spot = min(len(x) - 1, max(0, start - grain // 2))
        shape = np.exp(-(np.log2(f / centre[spot]) / width) ** 2)
        out[start:start + grain] += np.fft.irfft(np.fft.rfft(padded[start:start + grain] * window) * shape, grain) * window
    return out[grain:grain + len(x)] / 1.5 * 2


def ring(seconds, partials, attack=.0015):
    """Struck metal, glass, wood or stone: (frequency, gain, decay) each."""
    t = clock(seconds)
    return np.minimum(1, t / attack) * sum(g * np.sin(2 * np.pi * f * t + i) * np.exp(-t / d) for i, (f, g, d) in enumerate(partials))


def shards(mix, seconds, count, low, high, decay, start=0., spread=.3):
    """Many small pieces ringing one after another."""
    out = np.zeros(int(seconds * RATE))
    for _ in range(count):
        at = start + min(seconds * .9, mix.rng.exponential(spread))
        f = low * (high / low) ** mix.rng.random()
        piece = ring(decay * 5, [(f, 1, decay * mix.rng.uniform(.4, 1.3)), (f * mix.rng.uniform(1.4, 2.3), .5, decay * .5)])
        i = int(at * RATE)
        piece = piece[:max(0, len(out) - i)] * mix.rng.uniform(.25, 1) * np.exp(-at * 1.2)
        out[i:i + len(piece)] += piece
    return out


def bell(seconds, root, decay, sour=0.):
    """A church bell: the third above the strike note is minor, as in the real thing."""
    partials = [(.5, .55, 1.), (1., 1., .85), (1.19, .75, .6), (1.5, .35, .5), (2., .85, .42), (2.51, .35, .28),
                (2.66, .3, .25), (3.01, .28, .2), (4.17, .2, .13), (5.43, .13, .09), (6.8, .08, .06)]
    out = [(root * r * (1 + sour * (-1) ** i * (.02 + .013 * i)), g, decay * d) for i, (r, g, d) in enumerate(partials)]
    return ring(seconds, out + [(f * 1.0035, g * .6, d) for f, g, d in out], .001)


def pluck(seconds, freq, decay=.35, bright=.5):
    """A soft mallet note."""
    return ring(seconds, [(freq, 1, decay), (freq * 2, .28 * bright, decay * .6), (freq * 3.98, .4 * bright, decay * .22), (freq * 1.003, .5, decay)], .003)


def choir(seconds, freqs, vowel=(700, 1150, 2700), breath=.03, seed=3):
    """Voices on an open vowel."""
    t = clock(seconds)
    rng = np.random.default_rng(seed)
    source = np.zeros(len(t))
    for f in freqs:
        for _ in range(3):
            drift = f * (1 + .0035 * np.sin(2 * np.pi * rng.uniform(4.4, 5.8) * t + rng.uniform(0, 6)) + rng.uniform(-.004, .004))
            phase = np.cumsum(drift) / RATE + rng.random()
            source += (2 * (phase % 1) - 1) / 3
    source += breath * rng.uniform(-1, 1, len(t)) * len(freqs)
    return sum(g * band(source, c * .87, c * 1.15, 3) for c, g in zip(vowel, (1., .6, .2))) + .25 * band(source, 90, 420)


def growl(mix, seconds, start, end, rough=27., formants=(420, 950)):
    """A throat: a buzzing tone that shakes."""
    f = glide(seconds, start, end) * (1 + .05 * band(mix.noise(seconds), 4, 30) * 6)
    t = clock(seconds)
    buzz = 2 * (np.cumsum(f) / RATE % 1) - 1
    buzz = buzz * (.55 + .45 * np.sin(2 * np.pi * rough * t)) + .3 * mix.noise(seconds)
    return sum(band(buzz, c * .75, c * 1.3, 2) / (i + 1) for i, c in enumerate(formants)) + .5 * band(buzz, 60, 200)


def room(x, seconds, wet, dark=3500., seed=5):
    """The echo of a place, darker as it fades."""
    n = int(seconds * RATE)
    tail = np.random.default_rng(seed).uniform(-1, 1, n) * np.exp(-clock(seconds)[:n] / (seconds * .22))
    tail = band(tail, 160, dark, 1)
    tail /= np.sqrt(np.sum(tail ** 2))
    size = 1 << int(np.ceil(np.log2(len(x) + n)))
    return x + wet * np.fft.irfft(np.fft.rfft(x, size) * np.fft.rfft(tail, size), size)[:len(x)]


def drive(x, amount):
    return np.tanh(x * amount) / np.tanh(amount)


def thump(seconds, start, end, decay, bend=4.):
    return tone(glide(seconds, start, end, bend)) * fall(seconds, decay)


def crackle(mix, seconds, rate, low=900, high=6000):
    """Sparks at random moments."""
    x = np.where(mix.rng.random(int(seconds * RATE)) < rate / RATE, mix.rng.uniform(-1, 1, int(seconds * RATE)), 0)
    kernel = np.exp(-np.arange(400) / 60)
    return band(np.convolve(x, kernel)[:len(x)], low, high) * 3


def sound(name, seconds, level=1., loop=False):
    """Level 1 is a loud attack. Peaks and loudness are matched, so nothing sticks out. A loop joins its own end."""
    def register(make):
        SOUNDS[name] = (make, seconds, level)
        if loop:
            LOOPS.add(name)
        return make
    return register


# --- Heroes ------------------------------------------------------------------
@sound("PunchHit", .5)
def _(m):
    m.add(thump(.4, 170, 46, .11), 0, 1.2).add(band(m.noise(.05), 900, 7000) * fall(.05, .008), 0, 1.)
    m.add(ring(.45, [(214, .5, .11), (347, .45, .09), (553, .4, .07), (871, .25, .05), (1390, .2, .03)]), .002, .55)
    return drive(m.tape, 1.7)


@sound("DiveFlip", .5, .7)
def _(m):
    for at, top in ((0, 1500), (.17, 2100)):
        m.add(moving_band(m.noise(.3), np.concatenate([glide(.15, 380, top), glide(.15, top, 420)]), .55) * swell(.3, .5), at)
    m.add(tone(glide(.4, 190, 520)) * swell(.4, .4), 0, .12)
    return m.tape


@sound("DiveLand", .95)
def _(m):
    m.add(thump(.8, 120, 33, .24), 0, 1.3).add(band(m.noise(.3), 120, 1300) * fall(.3, .06), 0, 1.)
    m.add(ring(.6, [(163, .6, .16), (271, .5, .13), (438, .35, .09), (742, .25, .06)]), .004, .6)
    m.add(shards(m, .7, 26, 260, 1500, .014, .03, .16), 0, .45)
    return room(drive(m.tape, 1.5), .5, .25)


@sound("HookFire", .5, .8)
def _(m):
    m.add(thump(.12, 320, 90, .035), 0, .9).add(band(m.noise(.05), 700, 5000) * fall(.05, .01))
    m.add(moving_band(m.noise(.4), glide(.4, 3000, 900), .5) * fall(.4, .13), .015, .8)
    for i in range(15):
        m.add(ring(.05, [(1900 + 260 * (i % 3), 1, .008), (3150, .6, .006)]), .03 + i * .021, .32 * (1 - i / 18))
    return m.tape


@sound("PunchCharge", 1.05, .75)
def _(m):
    t = clock(1.05)
    rise = (t / 1.05) ** 1.4
    hum = tone(glide(1.05, 52, 172, .7), (1, .6, .45, .3, .2, .14))
    flutter = .7 + .3 * np.sin(2 * np.pi * np.cumsum(8 + 22 * rise) / RATE)
    m.add(hum * flutter * (.25 + .75 * rise), 0, .6)
    m.add(tone(glide(1.05, 420, 1500, .8)) * rise ** 2 * flutter, 0, .16)
    m.add(moving_band(m.noise(1.05), glide(1.05, 500, 4200, .8), .5) * rise ** 1.6, 0, .55)
    m.add(ring(.1, [(620, 1, .02), (1130, .7, .015)]), 0, .4)
    return drive(m.tape, 1.3) * np.minimum(1, (1.05 - t) / .02)


@sound("PunchHum", 2., .55, loop=True)
def _(m):
    # Every wave and beat fits the two seconds a whole number of times. The game bends pitch and loudness with the speed.
    t = clock(2.)
    beat = .72 + .28 * np.sin(2 * np.pi * 14 * t)
    hum = sum(g * np.sin(2 * np.pi * f * t + p) for f, g, p in
              ((92, 1., 0), (93, .6, 1), (184, .75, .4), (277, .5, 2), (368, .42, .9), (554, .3, 1.7), (921, .16, .2)))
    m.add(hum * beat, 0, .55)
    m.add(np.sin(2 * np.pi * 1290 * t + 2.2 * np.sin(2 * np.pi * 7 * t)) * (.5 + .5 * np.sin(2 * np.pi * 3 * t)), 0, .09)
    hiss = np.tile(m.noise(2.), 3)
    m.add(band(hiss, 700, 3800, 1.4)[2 * RATE:4 * RATE] * beat, 0, .5)
    return drive(m.tape, 1.2)


@sound("PunchFull", .6, .75)
def _(m):
    m.add(band(m.noise(.05), 1200, 9000) * fall(.05, .008), 0, .8).add(thump(.2, 260, 90, .05), 0, .8)
    m.add(ring(.6, [(784, 1, .16), (1175, .7, .13), (1568, .5, .1), (2637, .3, .06)]), .004, .7)
    return drive(m.tape, 1.2)


# --- Between the realms --------------------------------------------------------
@sound("RiftLeave", .9, .8)
def _(m):
    # Everything is pulled into one point.
    pull = np.linspace(0, 1, int(.62 * RATE)) ** 2.2
    m.add(moving_band(m.noise(.62), glide(.62, 260, 4200, 1.7), .5) * pull, 0, 1.4)
    m.add(tone(glide(.62, 70, 520, 1.9), (1, .5, .3, .2)) * pull, 0, .4)
    m.add(thump(.28, 180, 40, .08), .62, 1.).add(ring(.28, [(1046, .5, .07), (1568, .4, .05)]), .62, .25)
    return room(m.tape, .6, .22)


@sound("RealmFall", 2., .8)
def _(m):
    # Wind that gets louder and lower on the way down
    t = clock(2.)
    rush = .25 + .75 * (t / 2.) ** 1.3
    m.add(moving_band(m.noise(2.), glide(2., 2600, 700, .8), .7) * rush, 0, 1.3)
    m.add(moving_band(m.noise(2.), 1100 + 500 * np.sin(2 * np.pi * 5.5 * t), .3) * rush, 0, .8)
    m.add(tone(glide(2., 980, 260, 1.3), (1, .25)) * rush * (.8 + .2 * np.sin(2 * np.pi * 9 * t)), 0, .16)
    return m.tape * np.minimum(1, t / .12)


@sound("RealmLand", 2.6)
def _(m):
    m.add(thump(1., 130, 30, .3), 0, 1.5).add(band(m.noise(.5), 90, 1500) * fall(.5, .1), 0, 1.2)
    m.add(shards(m, .9, 30, 240, 1700, .016, .02, .2), 0, .45)
    # A warm chord opens over the new land.
    for at, root in ((.06, 196.), (.12, 294.), (.2, 392.), (.3, 494.)):
        m.add(bell(2.2, root, .75), at, .3)
    m.add(moving_band(m.noise(1.5), glide(1.5, 500, 3400, .7), .6) * swell(1.5, .25, 1.4), .05, .35)
    return room(drive(m.tape, 1.35), 1.4, .28)


@sound("PunchThrow", .8)
def _(m):
    m.add(thump(.5, 210, 40, .17), 0, 1.2).add(band(m.noise(.06), 500, 8000) * fall(.06, .012), 0, .9)
    m.add(moving_band(m.noise(.7), glide(.7, 2600, 260, 1.6), .7) * fall(.7, .22, .02), 0, 1.3)
    m.add(ring(.5, [(233, .6, .14), (377, .5, .1), (611, .35, .08)]), .01, .35)
    return room(drive(m.tape, 1.7), .4, .18)


def gunshot(m, size=1., tail=.55):
    m.add(m.noise(.02) * fall(.02, .0022, .0002), 0, 1.6)
    m.add(thump(.25, 260 / size, 52 / size, .05 * size, 6), 0, 1.5)
    m.add(band(m.noise(.25), 500, 3200) * fall(.25, .035 * size, .0005), 0, 1.7)
    m.add(band(m.noise(.4), 120, 900) * fall(.4, .075 * size, .001), 0, 1.)
    return room(drive(m.tape, 2.1), tail, .55, 2600)


@sound("RevolverShot", .8)
def _(m):
    x = gunshot(m)
    click = np.zeros(len(x))
    c = ring(.05, [(2300, 1, .006), (3900, .7, .004)])
    click[int(.13 * RATE):int(.13 * RATE) + len(c)] = c
    return x + .1 * click


@sound("RevolverReload", .62, .6)
def _(m):
    at = .0
    for i in range(6):
        m.add(ring(.06, [(1750 + 90 * i, 1, .009), (2900 + 60 * i, .7, .006), (4600, .3, .004)]), at, .8)
        m.add(band(m.noise(.02), 2000, 9000) * fall(.02, .003), at, .4)
        at += .068 - .004 * i
    m.add(ring(.18, [(820, 1, .025), (1410, .8, .02), (2350, .5, .012)]), .43, 1.2)
    m.add(thump(.1, 260, 120, .02), .43, .7)
    return m.tape


@sound("DeadeyeShot", 1.3)
def _(m):
    x = gunshot(m, 1.35, .9)
    lead = Mix("DeadeyeRing", 1.3)
    lead.add(ring(1.2, [(1174.7, .5, .3), (1760, .4, .24), (2637, .25, .15)]), .005)
    lead.add(moving_band(lead.noise(.6), glide(.6, 5200, 1100), .4) * fall(.6, .16), .01, .7)
    return x + .3 * lead.tape


@sound("StarSalvo", .45, .6)
def _(m):
    for i, f in enumerate((1318.5, 1661.2, 1975.5)):
        t = clock(.3)
        m.add(np.sin(2 * np.pi * f * t + 1.6 * np.exp(-t / .04) * np.sin(2 * np.pi * f * 2.01 * t)) * fall(.3, .07), i * .028, .4)
    m.add(moving_band(m.noise(.35), glide(.35, 900, 3000), .6) * swell(.35, .2), 0, .7)
    m.add(thump(.2, 330, 130, .05), 0, .6)
    return room(m.tape, .25, .15, 6000)


@sound("SunBolt", 1.)
def _(m):
    m.add(tone(glide(.1, 500, 1500)) * swell(.1, .8), 0, .35)
    m.add(thump(.8, 190, 40, .21), .06, 1.3)
    m.add(moving_band(m.noise(.8), glide(.8, 2400, 280, 2.), .9) * fall(.8, .2, .004), .06, 1.5)
    m.add(crackle(m, .8, 90) * fall(.8, .3), .09, .9)
    m.add(ring(.8, [(523.3, .4, .22), (784, .3, .18), (1046.5, .2, .14)]), .07, .4)
    return room(drive(m.tape, 1.6), .5, .2)


@sound("ScytheCut", .42, .75)
def _(m):
    m.add(moving_band(m.noise(.22), glide(.22, 1700, 6800, .7), .45) * swell(.22, .45), 0, 1.4)
    m.add(ring(.38, [(2093, .5, .07), (3322, .5, .06), (4730, .35, .045), (6450, .2, .03)]), .07, .4)
    m.add(thump(.12, 210, 80, .03), .07, .5)
    return m.tape


@sound("ScytheThrow", .75, .8)
def _(m):
    t = clock(.7)
    turns = .5 + .5 * np.sin(2 * np.pi * np.cumsum(glide(.7, 7, 17)) / RATE - 1.5)
    m.add(moving_band(m.noise(.7), 900 + 1700 * turns, .5) * (.25 + .75 * turns) * np.minimum(1, t / .03) * np.exp(-t / .45), 0, 1.6)
    m.add(ring(.7, [(1568, .5, .2), (2349, .4, .15), (3730, .2, .1)]), 0, .25)
    m.add(tone(glide(.5, 130, 230)) * swell(.5, .2), 0, .35)
    return m.tape


@sound("PhantomStep", .65, .8)
def _(m):
    m.add(moving_band(m.noise(.18), glide(.18, 260, 3000), .5) * np.linspace(0, 1, int(.18 * RATE)) ** 2, 0, 1.3)
    m.add(thump(.4, 330, 48, .1), .17, 1.)
    m.add(moving_band(m.noise(.4), glide(.4, 2800, 420), .5) * fall(.4, .1), .17, 1.)
    m.add(ring(.45, [(311.1, .4, .14), (466.2, .35, .12), (622.3, .3, .1)]), .17, .45)
    return room(m.tape, .5, .4, 4200)


@sound("SporeSpit", .34, .6)
def _(m):
    for i in range(4):
        f = m.rng.uniform(270, 420)
        m.add(tone(glide(.09, f, f * .42)) * fall(.09, .024, .003), i * .032, .8)
        m.add(band(m.noise(.06), 500, 2600) * fall(.06, .012), i * .032, .7)
    return m.tape


@sound("FlaskThrow", .42, .65)
def _(m):
    m.add(moving_band(m.noise(.35), np.concatenate([glide(.15, 500, 1700), glide(.2, 1700, 600)]), .5) * swell(.35, .4), 0, 1.3)
    m.add(ring(.2, [(2794, 1, .035), (4186, .6, .025)]), .02, .3).add(ring(.15, [(3136, 1, .03)]), .13, .16)
    return m.tape


@sound("FlaskBreak", 1.6, .95)
def _(m):
    # The crack: a dry snap, then the whole flask ringing for a moment before it is in pieces
    m.add(band(m.noise(.012), 2500, 15000, 1) * fall(.012, .0025, .0002), 0, 2.2)
    m.add(band(m.noise(.05), 3800, 14000) * fall(.05, .011, .0004), .001, 1.5)
    m.add(ring(.3, [(1370, .8, .03), (1392, .5, .026), (2290, 1, .036), (3480, .8, .03), (5120, .7, .024), (7050, .5, .018)], .0004), .001, .55)
    m.add(thump(.12, 210, 95, .022), 0, .5)
    # Shards fly apart, big ones first
    for i in range(34):
        at = .006 + m.rng.exponential(.055)
        f = m.rng.uniform(2300, 4300) if i < 10 else m.rng.uniform(4000, 9500)
        life = m.rng.uniform(.018, .05)
        piece = ring(life * 6, [(f, 1, life), (f * m.rng.uniform(1.31, 1.62), .6, life * .7), (f * m.rng.uniform(2.05, 2.6), .35, life * .45)], .0004)
        m.add(piece, at, m.rng.uniform(.1, .32) * np.exp(-at * 5))
    # Some of them bounce over the stones, quicker and softer each time
    for _ in range(9):
        f, life, at, gap = m.rng.uniform(3000, 7800), m.rng.uniform(.025, .06), m.rng.uniform(.07, .22), m.rng.uniform(.09, .17)
        gain = m.rng.uniform(.1, .2)
        for hop in range(6):
            wobble = f * m.rng.uniform(.985, 1.015)
            m.add(ring(life * 6, [(wobble, 1, life), (wobble * 1.47, .55, life * .7), (wobble * 2.32, .3, life * .4)], .0004), at, gain)
            at, gap, gain = at + gap, gap * .66, gain * .62
    # The brew splashes out and bubbles
    m.add(moving_band(m.noise(.42), glide(.42, 2600, 520, 2.), .7) * fall(.42, .085, .008), .012, 1.1)
    for _ in range(16):
        f = m.rng.uniform(360, 900)
        m.add(tone(glide(.055, f, f * m.rng.uniform(1.5, 2.1))) * fall(.055, .015, .003), m.rng.uniform(.05, .5), m.rng.uniform(.08, .22))
    # The remedy opens up: a warm, soft chord that breathes in
    for i, f in enumerate((293.7, 440, 587.3, 740, 880)):
        t = clock(1.4)
        m.add(tone(np.full(len(t), f) * (1 + .003 * np.sin(2 * np.pi * 5 * t + i)), (1, .22, .07)) * swell(1.4, .22, 1.6), .1 + i * .03, .11)
    m.add(moving_band(m.noise(1.2), glide(1.2, 1800, 6500), .5) * swell(1.2, .3), .12, .22)
    return room(m.tape, .8, .26, 7500)


@sound("EpidemicBloom", 1.3, .9)
def _(m):
    m.add(tone(glide(.6, 58, 150), (1, .5, .3)) * swell(.6, .55), 0, .8)
    m.add(moving_band(m.noise(1.), np.concatenate([glide(.35, 220, 1500), glide(.65, 1500, 400)]), .8) * swell(1., .35), 0, 1.3)
    for _ in range(22):
        f = m.rng.uniform(180, 700)
        m.add(tone(glide(.07, f, f * 1.9)) * fall(.07, .02, .004), m.rng.uniform(.18, .95), m.rng.uniform(.15, .4))
    m.add(choir(1.1, (146.8, 220, 293.7, 370)) * swell(1.1, .4), .12, 1.)
    return room(m.tape, .6, .3)


# --- Enemies -----------------------------------------------------------------
@sound("ChargerSnort", .75, .85)
def _(m):
    for at, length, gain in ((0, .26, 1.), (.31, .4, 1.25)):
        m.add(moving_band(m.noise(length), glide(length, 900, 330), .7) * swell(length, .2, 1.3), at, 1.5 * gain)
        m.add(growl(m, length, 88, 58, 24, (260, 620)) * swell(length, .25, 1.2), at, 1.3 * gain)
    return drive(m.tape, 1.5)


@sound("ChargerRush", .85)
def _(m):
    m.add(growl(m, .5, 120, 74, 31, (330, 800)) * swell(.5, .15, 1.2), 0, 1.5)
    for i in range(8):
        m.add(thump(.16, 125, 44, .045), .02 + i * .083, 1.1)
        m.add(band(m.noise(.09), 200, 1700) * fall(.09, .018), .02 + i * .083, .8)
    m.add(moving_band(m.noise(.8), glide(.8, 260, 900), .8) * swell(.8, .45, 1.2), 0, 1.)
    return drive(m.tape, 1.5)


@sound("BoulderHeave", .62, .85)
def _(m):
    grind = band(m.noise(.55), 90, 900) * (.35 + np.abs(band(m.noise(.55), 5, 28)) * 9)
    m.add(grind * swell(.55, .5, 1.), 0, 1.4)
    m.add(growl(m, .5, 62, 96, 21, (240, 560)) * swell(.5, .7, 1.4), .04, 1.1)
    m.add(shards(m, .5, 16, 240, 1300, .012, .05, .16), 0, .5)
    m.add(thump(.2, 170, 60, .05), .03, .9)
    return drive(m.tape, 1.5)


@sound("BoulderThrow", .7)
def _(m):
    m.add(moving_band(m.noise(.6), np.concatenate([glide(.16, 240, 820), glide(.44, 820, 190)]), .8) * swell(.6, .27, 1.5), 0, 2.2)
    m.add(tone(glide(.4, 105, 58), (1, .4, .2)) * swell(.4, .2), 0, .7)
    m.add(growl(m, .3, 118, 72, 28, (340, 760)) * swell(.3, .2), 0, 1.1)
    return drive(m.tape, 1.3)


@sound("ObsidianShatter", 1.2)
def _(m):
    m.add(thump(.8, 150, 34, .2), 0, 1.3).add(band(m.noise(.12), 700, 9000) * fall(.12, .02), 0, 1.3)
    m.add(band(m.noise(.6), 120, 1100) * fall(.6, .13), 0, 1.)
    m.add(shards(m, 1., 60, 1100, 6200, .02, .004, .13), 0, .5).add(shards(m, 1.1, 24, 280, 1100, .02, .05, .25), 0, .5)
    return room(drive(m.tape, 1.5), .6, .22, 4500)


@sound("RubbleHit", .3, .5)
def _(m):
    m.add(ring(.15, [(410, 1, .02), (765, .8, .015), (1240, .6, .011), (2080, .3, .007)]), 0, .8)
    m.add(band(m.noise(.12), 400, 3600) * fall(.12, .02), 0, 1.).add(shards(m, .25, 7, 400, 1700, .009, .02, .06), 0, .4)
    return m.tape


@sound("PrismShot", .42, .7)
def _(m):
    t = clock(.35)
    f = glide(.35, 2700, 1250, 2.)
    m.add(np.sin(2 * np.pi * np.cumsum(f) / RATE + 2.2 * np.exp(-t / .05) * np.sin(2 * np.pi * np.cumsum(f * 1.41) / RATE)) * fall(.35, .075), 0, .8)
    m.add(ring(.35, [(2637, .4, .08), (3951, .3, .05)]), 0, .4)
    m.add(moving_band(m.noise(.2), glide(.2, 5200, 1300), .5) * fall(.2, .045), 0, 1.)
    return m.tape


@sound("PrismHit", .4, .55)
def _(m):
    m.add(band(m.noise(.03), 2500, 12000) * fall(.03, .005), 0, 1.).add(shards(m, .35, 15, 2400, 7600, .02, 0, .035), 0, .5)
    m.add(thump(.1, 330, 140, .022), 0, .5)
    return m.tape


@sound("LanternCast", .85, .8)
def _(m):
    for i in range(3):
        m.add(moving_band(m.noise(.4), np.concatenate([glide(.1, 260, 1300), glide(.3, 1300, 420)]), .7) * swell(.4, .2, 1.5), i * .06, 1.)
    m.add(choir(.8, (164.8, 196, 246.9), (420, 860, 2400), .1) * swell(.8, .3, 1.4), 0, 1.4)
    m.add(ring(.6, [(740, .4, .12), (1109, .3, .09)]), 0, .3).add(crackle(m, .6, 45) * fall(.6, .25), .05, .6)
    return room(m.tape, .4, .25)


@sound("ClawSwipe", .45, .75)
def _(m):
    for at, top in ((0, 3400), (.075, 4600)):
        m.add(moving_band(m.noise(.2), glide(.2, top, 1100), .5) * swell(.2, .25), at, 1.4)
        m.add(ring(.15, [(2489, .5, .03), (3729, .4, .022)]), at + .03, .25)
    m.add(growl(m, .32, 210, 130, 38, (720, 1500)) * swell(.32, .25), 0, .9)
    return m.tape


@sound("JackalBark", .5, .75)
def _(m):
    for at, start, gain in ((0, 235, 1.), (.15, 270, 1.2)):
        m.add(growl(m, .2, start, start * .52, 47, (620, 1250)) * swell(.2, .2, 1.3), at, 1.6 * gain)
    m.add(moving_band(m.noise(.3), glide(.3, 700, 1900), .6) * swell(.3, .5), .17, .8)
    return drive(m.tape, 1.6)


@sound("EmberBreath", .8, .85)
def _(m):
    t = clock(.75)
    body = band(m.noise(.75), 130, 1900, 1.2) * (.75 + .25 * np.sin(2 * np.pi * 23 * t) * np.sin(2 * np.pi * 3.1 * t))
    m.add(body * swell(.75, .28, 1.), 0, 1.7).add(crackle(m, .75, 150) * swell(.75, .4, 1.), 0, 1.)
    m.add(growl(m, .6, 105, 82, 29, (430, 900)) * swell(.6, .3), 0, .8)
    return drive(m.tape, 1.3)


@sound("FrostBreath", .85, .8)
def _(m):
    m.add(moving_band(m.noise(.8), np.concatenate([glide(.3, 1500, 3600), glide(.5, 3600, 1800)]), .6) * swell(.8, .3, 1.), 0, 1.7)
    m.add(shards(m, .8, 34, 2600, 8200, .03, 0, .25), 0, .33)
    m.add(growl(m, .6, 120, 92, 27, (480, 980)) * swell(.6, .3), 0, .6)
    return m.tape


@sound("PounceLand", .6, .85)
def _(m):
    m.add(thump(.35, 165, 48, .085), 0, 1.2).add(band(m.noise(.2), 260, 2600) * fall(.2, .04), 0, 1.)
    m.add(moving_band(m.noise(.45), glide(.45, 1500, 380), .8) * fall(.45, .13, .015), .02, 1.2)
    m.add(crackle(m, .5, 80) * fall(.5, .15), .03, .7)
    return drive(m.tape, 1.4)


@sound("MothlingCall", .5, .5)
def _(m):
    t = clock(.45)
    f = glide(.45, 880, 1318) * (1 + .025 * np.sin(2 * np.pi * 31 * t))
    m.add(tone(f, (1, .22, .1)) * (.45 + .55 * np.sin(2 * np.pi * 31 * t) ** 2) * swell(.45, .3, 1.3), 0, .7)
    m.add(band(m.noise(.45), 1200, 5000) * np.sin(2 * np.pi * 15.5 * t) ** 6 * swell(.45, .4, 1.), 0, .9)
    m.add(pluck(.4, 1760, .12), 0, .18)
    return room(m.tape, .35, .3, 6500)


@sound("HexRitual", 1.05, .8)
def _(m):
    m.add(choir(1., (116.5, 164.8, 233.1), (380, 800, 2300), .12) * swell(1., .55, 1.6), 0, 1.7)
    m.add(moving_band(m.noise(1.), glide(1., 420, 2800), .45) * swell(1., .72, 2.), 0, 1.1)
    m.add(ring(.7, [(466.2, .5, .2), (659.3, .45, .17), (932.3, .25, .12)]), .03, .35)
    m.add(tone(glide(.9, 180, 70), (1, .3)) * swell(.9, .2), 0, .5)
    return room(m.tape, .6, .3)


@sound("MagmaSpit", .6, .85)
def _(m):
    t = clock(.3)
    m.add(growl(m, .28, 74, 108, 33, (300, 640)) * swell(.28, .7, 1.2), 0, 1.4)
    m.add(tone(glide(.3, 110, 420) * (1 + .12 * np.sin(2 * np.pi * 26 * t))) * swell(.3, .4), .16, .9)
    m.add(moving_band(m.noise(.35), glide(.35, 2100, 500), .8) * fall(.35, .1, .01), .2, 1.4)
    m.add(crackle(m, .35, 100) * fall(.35, .15), .22, .7)
    return drive(m.tape, 1.5)


@sound("MagmaSplash", 1.4, .9)
def _(m):
    m.add(thump(.5, 140, 42, .13), 0, 1.2)
    m.add(moving_band(m.noise(.6), glide(.6, 1300, 300, 2.), .9) * fall(.6, .13, .006), 0, 1.7)
    for _ in range(12):
        f = m.rng.uniform(90, 260)
        m.add(tone(glide(.11, f, f * 2.1)) * fall(.11, .03, .006), m.rng.uniform(.06, .8), m.rng.uniform(.2, .5))
    m.add(band(m.noise(1.3), 3200, 9500) * fall(1.3, .42, .05), .04, .4).add(crackle(m, 1.3, 60) * fall(1.3, .5), .05, .8)
    return drive(m.tape, 1.3)


@sound("BorerDig", 1.1, .85)
def _(m):
    grind = band(m.noise(1.05), 70, 760) * (.3 + np.abs(band(m.noise(1.05), 9, 40)) * 9)
    m.add(grind * swell(1.05, .3, 1.), 0, 1.6).add(tone(glide(1., 76, 40), (1, .5, .25)) * swell(1., .25, 1.), 0, .7)
    m.add(shards(m, 1., 36, 220, 1300, .012, .02, .35), 0, .5)
    return drive(m.tape, 1.4)


@sound("BorerErupt", 1.3)
def _(m):
    m.add(thump(.9, 135, 32, .24), 0, 1.5).add(band(m.noise(.8), 90, 1500) * fall(.8, .17), 0, 1.7)
    m.add(growl(m, .6, 104, 60, 26, (330, 700)) * swell(.6, .25), .05, 1.1)
    m.add(shards(m, 1.2, 64, 230, 1700, .014, .03, .3), 0, .6)
    return room(drive(m.tape, 1.6), .5, .18, 2600)


@sound("AcidSpit", 1., .9)
def _(m):
    # It hawks, retches and spits: a wet rattle in the throat, then the burst from the lips
    rattle = .5 + .5 * np.sign(np.sin(2 * np.pi * np.cumsum(glide(.53, 19, 34)) / RATE))
    m.add(growl(m, .53, 92, 138, 38, (520, 1350)) * swell(.53, .8, 1.1), 0, 1.1)
    m.add(band(m.noise(.53), 700, 2600) * rattle * swell(.53, .85, 1.3), 0, 1.)
    m.add(band(m.noise(.03), 300, 5200) * fall(.03, .006, .0005), .55, 1.8)
    m.add(moving_band(m.noise(.26), glide(.26, 3400, 900, 2.), .9) * fall(.26, .06, .004), .55, 2.2)
    m.add(tone(glide(.16, 520, 150, 2.)) * fall(.16, .05, .004), .56, .9)
    for _ in range(9):
        f = m.rng.uniform(380, 950)
        m.add(tone(glide(.045, f, f * 1.9)) * fall(.045, .012, .002), m.rng.uniform(.59, .87), m.rng.uniform(.2, .45))
    return drive(m.tape, 1.25)


@sound("AcidSplash", 2.1, .85)
def _(m):
    # A wet slap, bubbles, and the ground hissing long after
    m.add(band(m.noise(.14), 250, 3800) * fall(.14, .03, .001), 0, 2.).add(thump(.25, 190, 62, .05), 0, .9)
    m.add(moving_band(m.noise(.4), glide(.4, 2600, 600, 2.), .9) * fall(.4, .09, .004), .01, 1.5)
    t = clock(2.05)
    hiss = band(m.noise(2.05), 4200, 13000) * (.7 + .3 * band(m.noise(2.05), 3, 14) * 14)
    m.add(hiss * np.minimum(1, t / .09) * np.exp(-t / .75), .04, 1.15)
    m.add(crackle(m, 2., 130, 2600, 9000) * np.exp(-clock(2.) / .8), .05, .8)
    for _ in range(26):
        at, f = m.rng.uniform(.06, 1.6), m.rng.uniform(240, 820)
        m.add(tone(glide(.07, f, f * m.rng.uniform(1.7, 2.6))) * fall(.07, .018, .004), at, m.rng.uniform(.15, .5) * np.exp(-at * .9))
    return m.tape


@sound("BorerCurl", .75, .8)
def _(m):
    # Plates snap shut one over another, then the ball spins up
    for i in range(8):
        f = 380 + 55 * i
        m.add(ring(.09, [(f, 1, .016), (f * 2.3, .6, .010), (f * 3.9, .3, .006)]), .02 + i * .036, .55)
        m.add(band(m.noise(.02), 900, 6000) * fall(.02, .004), .02 + i * .036, .6)
    t = clock(.5)
    spin = .35 + .65 * np.abs(np.sin(np.pi * np.cumsum(glide(.5, 7, 21)) / RATE))
    m.add(band(m.noise(.5), 120, 1100) * spin * swell(.5, .75, 1.2), .25, 1.7)
    return drive(m.tape, 1.3)


@sound("BorerBounce", .55, .85)
def _(m):
    m.add(thump(.35, 150, 48, .07), 0, 1.3).add(band(m.noise(.1), 200, 2200) * fall(.1, .02), 0, 1.)
    for i, f in enumerate((430, 610, 820)):
        m.add(ring(.14, [(f, 1, .022), (f * 2.4, .5, .013)]), .004 + i * .018, .4)
    m.add(shards(m, .4, 16, 300, 1500, .012, .03, .12), 0, .5)
    return drive(m.tape, 1.4)


@sound("MirrorCharge", .8, .7)
def _(m):
    # Light gathers in the glass: two rubbed notes that climb and beat against each other
    t = clock(.78)
    for f, g in ((587, .6), (594, .5), (1174, .35), (1766, .25)):
        m.add(tone(glide(.78, f, f * 1.5, .6)) * (t / .78) ** 1.4 * np.minimum(1, (.78 - t) / .02), 0, g)
    m.add(moving_band(m.noise(.78), glide(.78, 2200, 9000, .7), .3) * swell(.78, .9, 1.8), 0, .9)
    return room(m.tape, .3, .2, 9000)


@sound("MirrorRay", .6, .9)
def _(m):
    # A glassy zap, sharp at the front with a falling tail
    m.add(band(m.noise(.015), 2500, 14000) * fall(.015, .003, .0002), 0, 1.5)
    m.add(tone(glide(.3, 3900, 700, 3.), (1, .45, .3, .15)) * fall(.3, .07, .001), 0, 1.)
    m.add(tone(glide(.25, 420, 130, 2.)) * fall(.25, .06), 0, .7)
    m.add(ring(.5, [(1976, .5, .12), (2960, .4, .09), (4434, .3, .05)]), .01, .45)
    return room(m.tape, .3, .2, 9000)


@sound("ShieldClap", 1.1, .95)
def _(m):
    # Two slabs of jade slammed together
    m.add(band(m.noise(.03), 600, 7000) * fall(.03, .006, .0004), 0, 1.7).add(thump(.5, 150, 46, .12), 0, 1.4)
    m.add(ring(.9, [(311, 1, .14), (523, .8, .19), (784, .6, .15), (1245, .4, .08), (1905, .25, .05)]), 0, .75)
    m.add(ring(.9, [(318, .8, .13), (533, .6, .17), (1262, .3, .07)]), .012, .6)
    m.add(moving_band(m.noise(.5), glide(.5, 1500, 260, 2.), .9) * fall(.5, .1, .004), .01, 1.1)
    m.add(shards(m, .9, 26, 380, 2200, .016, .05, .2), 0, .4)
    return room(drive(m.tape, 1.3), .5, .2, 4000)


@sound("TenguScreech", .85, .85)
def _(m):
    # A hoarse raptor's cry that calls the storm
    t = clock(.62)
    f = np.concatenate([glide(.10, 1150, 2750), glide(.20, 2750, 2450), glide(.32, 2450, 1050)])[:len(t)]
    f = np.pad(f, (0, len(t) - len(f)), mode="edge")
    rasp = 1 + .05 * np.sin(2 * np.pi * 58 * t) + .03 * np.sin(2 * np.pi * 91 * t)
    cry = tone(f * rasp, (1, .7, .5, .3, .2)) * (.7 + .3 * np.sin(2 * np.pi * 58 * t))
    m.add(cry * np.minimum(1, t / .02) * np.minimum(1, (.62 - t) / .18), 0, .8)
    m.add(moving_band(m.noise(.62), f * 1.3, .5) * swell(.62, .3, 1.2), 0, 1.3)
    m.add(crackle(m, .5, 120, 2200, 9000) * swell(.5, .7), .25, .8)
    return room(m.tape, .6, .25, 6000)


@sound("ThunderStrike", 1.2, .9)
def _(m):
    # Close lightning: the crack tears, the boom rolls after it
    m.add(m.noise(.012) * fall(.012, .002, .0002), 0, 1.8)
    for _ in range(7):
        m.add(band(m.noise(.03), 1400, 12000) * fall(.03, .006, .0004), m.rng.uniform(0, .09), m.rng.uniform(.5, 1.2))
    m.add(moving_band(m.noise(.5), glide(.5, 5200, 420, 2.5), 1.) * fall(.5, .09, .001), 0, 1.7)
    m.add(thump(.9, 110, 34, .24), .015, 1.2)
    m.add(band(m.noise(1.1), 50, 420) * fall(1.1, .3, .03) * (.7 + .3 * np.sin(2 * np.pi * 9 * clock(1.1))), .03, 1.7)
    return room(drive(m.tape, 1.5), .5, .2, 3200)


@sound("TenguDive", .75, .8)
def _(m):
    t = clock(.55)
    f = np.concatenate([glide(.08, 1500, 2350), glide(.47, 2350, 1250)])[:len(t)]
    rasp = 1 + .035 * np.sin(2 * np.pi * 74 * t)
    m.add(tone(f * rasp, (1, .5, .3, .15)) * swell(.55, .2, 1.3), 0, .5)
    m.add(moving_band(m.noise(.65), np.concatenate([glide(.25, 500, 2400), glide(.4, 2400, 600)]), .6) * swell(.65, .4, 1.5), .04, 1.5)
    buzz = np.sign(np.sin(2 * np.pi * 118 * t)) * (m.rng.random(len(t)) < .5)
    m.add(band(buzz, 1500, 7500) * swell(.55, .5), .08, .35)
    return m.tape


@sound("SentinelLeap", .75, .9)
def _(m):
    grind = band(m.noise(.3), 110, 850) * (.4 + np.abs(band(m.noise(.3), 8, 30)) * 8)
    m.add(grind * swell(.3, .4, 1.), 0, 1.3).add(thump(.4, 125, 42, .1), .06, 1.2)
    m.add(moving_band(m.noise(.6), np.concatenate([glide(.2, 220, 760), glide(.4, 760, 240)]), .8) * swell(.6, .35, 1.4), .08, 2.)
    m.add(ring(.5, [(277, .5, .1), (415, .4, .08)]), .07, .4)
    return drive(m.tape, 1.3)


@sound("MirrorReflect", .7, .85)
def _(m):
    m.add(ring(.65, [(1318.5, .6, .2), (1975.5, .55, .17), (2960, .45, .13), (4434, .3, .08), (6645, .16, .05)]), 0, .9)
    m.add(ring(.65, [(1325, .4, .2), (2974, .3, .12)]), .01, .6)
    m.add(moving_band(m.noise(.25), glide(.25, 1500, 7000), .4) * swell(.25, .3), .01, 1.1)
    m.add(band(m.noise(.02), 2000, 12000) * fall(.02, .003), 0, .9)
    return room(m.tape, .45, .25, 8000)


@sound("ShellOpen", .75, .7)
def _(m):
    for i in range(9):
        m.add(ring(.05, [(920 + 70 * i, 1, .007), (1810 + 120 * i, .6, .005)]), .02 + i * .034, .55)
    t = clock(.6)
    m.add(tone(glide(.6, 190, 430) * (1 + .03 * np.sin(2 * np.pi * 37 * t)), (1, .5, .35, .2)) * swell(.6, .6, 1.4), .05, .35)
    m.add(moving_band(m.noise(.4), glide(.4, 800, 3200), .5) * swell(.4, .7), .25, .8)
    m.add(ring(.4, [(1568, .5, .1), (2349, .4, .08)]), .33, .3)
    return m.tape


@sound("ShardFan", .75, .9)
def _(m):
    m.add(band(m.noise(.05), 1500, 12000) * fall(.05, .01), 0, 1.3).add(thump(.25, 300, 90, .05), 0, .8)
    m.add(shards(m, .7, 40, 1700, 7000, .026, 0, .08), 0, .5)
    m.add(moving_band(m.noise(.45), glide(.45, 4600, 1200), .6) * fall(.45, .12), 0, 1.4)
    return room(m.tape, .35, .2, 7000)


@sound("BellSwing", 1.15, .7)
def _(m):
    t = clock(1.1)
    for i in range(3):
        creak = tone(glide(.24, 310 + 40 * i, 470 + 30 * i) * (1 + .08 * np.sin(2 * np.pi * 46 * clock(.24))), (1, .7, .5, .3))
        m.add(band(creak, 300, 2600) * swell(.24, .5), .02 + i * .36, .3)
        m.add(bell(.7, 392, .25), .16 + i * .33, .13 + .11 * i)
    m.add(tone(glide(1.1, 98, 98), (1, .5, .3)) * (t / 1.1) ** 2, 0, .4)
    return m.tape * np.minimum(1, (1.15 - clock(1.15)) / .05)


@sound("BellToll", 2.8)
def _(m):
    m.add(bell(2.8, 174.6, 1.25), 0, .9).add(band(m.noise(.05), 700, 6000) * fall(.05, .009), 0, .8)
    m.add(thump(.6, 120, 43, .17), 0, 1.1).add(moving_band(m.noise(.6), glide(.6, 1200, 240), .9) * fall(.6, .16, .01), 0, .8)
    return room(drive(m.tape, 1.2), .9, .3)


@sound("BellBreak", 1.7)
def _(m):
    m.add(bell(1.6, 233.1, .4, 1.), 0, .9).add(band(m.noise(.09), 800, 9000) * fall(.09, .016), 0, 1.2)
    m.add(shards(m, 1.4, 34, 480, 3200, .045, .01, .22), 0, .42).add(thump(.4, 150, 45, .1), 0, 1.)
    m.add(tone(glide(.8, 392, 196)) * fall(.8, .3, .02), .06, .2)
    return room(drive(m.tape, 1.3), .7, .25)


@sound("WardChime", .9, .5)
def _(m):
    m.add(bell(.9, 880, .42), 0, .7).add(bell(.8, 1318.5, .3), .06, .35)
    return room(m.tape, .5, .3, 7000)


@sound("PufferFuse", .86, .85)
def _(m):
    t = clock(.86)
    x = t / .86
    m.add(band(m.noise(.86), 2600, 9500) * (.3 + .7 * x), 0, .9).add(crackle(m, .86, 170) * (.4 + .6 * x), 0, .8)
    beat = np.sin(np.pi * np.cumsum(7 + 26 * x ** 1.5) / RATE) ** 8
    m.add(tone(glide(.86, 520, 1180, .7), (1, .4)) * beat * (.4 + .6 * x), 0, .75)
    m.add(tone(glide(.86, 70, 150, .6), (1, .6, .4)) * x ** 1.6, 0, .7)
    return drive(m.tape, 1.2) * np.minimum(1, t / .015)


@sound("PufferBoom", 1.35)
def _(m):
    m.add(m.noise(.02) * fall(.02, .003, .0003), 0, 1.4).add(thump(1., 180, 34, .27), 0, 1.6)
    m.add(moving_band(m.noise(1.1), glide(1.1, 2100, 170, 2.2), 1.) * fall(1.1, .26, .003), 0, 2.2)
    m.add(crackle(m, 1.1, 90, 500, 4500) * fall(1.1, .35), .05, 1.).add(shards(m, 1.1, 22, 260, 1200, .014, .08, .28), 0, .4)
    return room(drive(m.tape, 1.9), .6, .22, 2600)


# --- Chests ------------------------------------------------------------------
def latch(m, at, pitch=1., gain=1.):
    m.add(ring(.22, [(p * pitch, g, d) for p, g, d in ((610, 1, .028), (1130, .8, .022), (1890, .55, .015), (3240, .35, .009))]), at, .8 * gain)
    m.add(band(m.noise(.05), 800, 7000) * fall(.05, .007), at, .8 * gain).add(thump(.13, 240 * pitch, 85 * pitch, .03), at, gain)


def rattle(m, at, pitch, gain):
    # The lid jumps against a latch and clatters back
    latch(m, at, pitch, gain)
    for i in range(4):
        m.add(ring(.09, [(p * pitch, g, .012) for p, g in ((420, 1), (980, .6), (1730, .3))]), at + .05 + i * .034, .5 * gain * .72 ** i)


def pressure(m, seconds, root, gain):
    """Light gathers under the lid: a rising hum and a breath drawn in."""
    x = np.linspace(0, 1, int(seconds * RATE))
    m.add(tone(glide(seconds, root, root * 2, .7), (1, .5, .3, .15)) * x ** 2.2, 0, .3 * gain)
    m.add(moving_band(m.noise(seconds), glide(seconds, 420, 4200, .7), .5) * x ** 3, 0, 1.1 * gain)


# ADuckLootChest::GetBurstSeconds holds the moment the lid flies open: .7 here and 1.1 for the large one.
@sound("ChestUnlock", 2.1, .95)
def _(m):
    for i in range(3):
        rattle(m, i * .7 / 3, 1.12 - .12 * i, .45 + .22 * i)
    pressure(m, .7, 147, .8)
    creak = tone(glide(.24, 230, 430) * (1 + .1 * np.sin(2 * np.pi * 52 * clock(.24))), (1, .8, .6, .4))
    m.add(band(creak, 250, 1800) * swell(.24, .7), .5, .22)
    latch(m, .7, .8, 1.2)
    m.add(thump(.6, 125, 40, .16), .7, 1.4)
    m.add(moving_band(m.noise(.9), np.concatenate([glide(.12, 700, 2600), glide(.78, 2600, 6500)]), .8) * fall(.9, .24, .02), .7, 1.5)
    m.add(ring(.3, [(330, 1, .05), (512, .7, .04), (890, .4, .03)]), .94, .4)
    for i, f in enumerate((587.3, 880, 1174.7, 1480, 1760, 2349.3)):
        m.add(pluck(1., f, .3, .8), .72 + i * .036, .24)
    return room(m.tape, .7, .3, 6500)


@sound("LargeChestOpen", 3.1)
def _(m):
    for i in range(3):
        rattle(m, i * 1.1 / 3, .86 - .13 * i, .7 + .25 * i)
        m.add(thump(.3, 95, 45, .08), i * 1.1 / 3, .5 + .2 * i)
    grind = band(m.noise(.9), 80, 700) * (.35 + np.abs(band(m.noise(.9), 6, 26)) * 8)
    m.add(grind * swell(.9, .8, 1.3), .2, .8)
    pressure(m, 1.1, 73.4, 1.2)
    rise = choir(1.1, (146.8, 220, 293.7), (430, 850, 2300), .06)
    m.add(rise * np.linspace(0, 1, len(rise)) ** 2, 0, .8)
    m.add(thump(1.1, 112, 30, .34), 1.1, 1.9)
    m.add(moving_band(m.noise(1.4), np.concatenate([glide(.15, 500, 2200), glide(1.25, 2200, 5600)]), .9) * fall(1.4, .36, .02), 1.1, 1.8)
    m.add(ring(.5, [(210, 1, .09), (337, .7, .07), (586, .4, .04)]), 1.38, .5)
    m.add(choir(1.9, (146.8, 220, 293.7, 440, 587.3)) * swell(1.9, .1, 1.3), 1.1, 1.6)
    for i, f in enumerate((293.7, 440, 587.3, 740, 880, 1174.7, 1480, 1760)):
        m.add(pluck(1.6, f, .55, .8), 1.13 + i * .048, .26)
    return room(m.tape, 1., .36, 5500)


@sound("BigChestOpen", 2.2)
def _(m):
    for i in range(3):
        latch(m, i * .13, 1. - .13 * i, .8 + .25 * i)
    grind = band(m.noise(.6), 80, 700) * (.35 + np.abs(band(m.noise(.6), 6, 26)) * 8)
    m.add(grind * swell(.6, .5, 1.), .3, 1.)
    m.add(thump(.9, 105, 32, .3), .56, 1.5)
    m.add(moving_band(m.noise(1.2), np.concatenate([glide(.3, 240, 1200), glide(.9, 1200, 4800)]), .8) * swell(1.2, .22, 1.4), .5, 1.6)
    m.add(choir(1.5, (146.8, 220, 293.7, 440)) * swell(1.5, .22, 1.3), .56, 1.4)
    for i, f in enumerate((293.7, 440, 587.3, 740, 880, 1174.7, 1480)):
        m.add(pluck(1.3, f, .5, .8), .6 + i * .05, .24)
    return room(m.tape, .9, .35, 5500)


def flight(m, root, voices, gain=.5):
    """The item is thrown out of the chest. The pitch follows it up and down again."""
    m.add(moving_band(m.noise(.3), glide(.3, 500, 2800), .5) * swell(.3, .25), 0, .9)
    m.add(tone(glide(.14, 240, 640)) * swell(.14, .5), 0, .4)
    n = int(1.36 * RATE)
    t = np.arange(n) / RATE
    height = np.clip(1 - ((t - .63) / .74) ** 2, 0, 1)
    wobble = 1 + .008 * np.sin(2 * np.pi * 9 * t)
    shape = np.minimum(1, t / .08) * (.35 + .65 * (t / t[-1]) ** 1.2)
    for ratio, share in voices:
        m.add(tone(root * ratio * 2 ** (1.15 * height) * wobble, (1, .22, .08)) * shape, 0, gain * share)
    m.add(moving_band(m.noise(1.36), 900 * 2 ** (1.6 * height), .35) * shape, 0, .55)


@sound("LootFallCommon", 1.45, .5)
def _(m):
    flight(m, 392, ((1, 1),))
    return room(m.tape, .4, .2, 5500)


@sound("LootFallRare", 1.45, .6)
def _(m):
    flight(m, 392, ((1, 1), (1.5, .6)))
    for i in range(7):
        m.add(pluck(.5, 1568 * (1, 1.25, 1.5, 2)[i % 4], .12, .9), .25 + i * .15, .1 + .015 * i)
    return room(m.tape, .5, .26, 6500)


@sound("LootFallEpic", 1.5, .72)
def _(m):
    flight(m, 330, ((1, 1), (1.26, .6), (1.5, .7), (2, .35)), .42)
    m.add(shards(m, 1.4, 34, 2600, 6500, .05, .2, .5), 0, .14)
    voices = choir(1.4, (165, 247, 330, 415))
    m.add(voices * np.linspace(0, 1, len(voices)) ** 1.6, 0, 1.)
    m.add(thump(.3, 100, 50, .08), 0, .7)
    return room(m.tape, .7, .32, 6500)


@sound("LootFallLegendary", 1.55, .9)
def _(m):
    # Everything holds its breath: a drum that beats faster and faster under a swelling choir
    flight(m, 294, ((1, 1), (1.26, .7), (1.5, .8), (2, .6), (2.52, .3)), .36)
    voices = choir(1.42, (147, 220, 294, 370, 440))
    m.add(voices * np.linspace(0, 1, len(voices)) ** 1.8, 0, 2.)
    beat, step = 0., .24
    while beat < 1.32:
        m.add(thump(.24, 105, 42, .07), beat, .6 + .7 * beat)
        beat += step
        step = max(.07, step * .82)
    m.add(shards(m, 1.4, 70, 2300, 7500, .05, .1, .7), 0, .2)
    m.add(moving_band(m.noise(1.4), glide(1.4, 300, 5200, .6), .6) * np.linspace(0, 1, int(1.4 * RATE)) ** 2.5, 0, 1.5)
    return room(m.tape, .9, .38, 6500)


def reward(m, notes, step, decay, gain=.42, at=.05):
    # It hits the ground, then shows what it is
    m.add(thump(.25, 150, 55, .05), 0, .9)
    m.add(band(m.noise(.12), 300, 3500) * fall(.12, .025), 0, .7)
    for i, f in enumerate(notes):
        m.add(pluck(decay * 3.2, f, decay, .8), at + i * step, gain)


@sound("LootCommon", .95, .6)
def _(m):
    reward(m, (659.3, 987.8), .085, .2)
    return room(m.tape, .4, .22, 6000)


@sound("LootRare", 1.3, .7)
def _(m):
    reward(m, (523.3, 659.3, 784, 1046.5), .072, .27)
    return room(m.tape, .5, .28, 6500)


@sound("LootEpic", 1.9, .8)
def _(m):
    reward(m, (440, 554.4, 659.3, 880, 1108.7, 1318.5), .068, .4)
    m.add(choir(1.3, (220, 277.2, 329.6, 440)) * swell(1.3, .3, 1.4), .12, .8)
    m.add(shards(m, 1.4, 22, 2600, 6500, .05, .3, .25), 0, .1)
    return room(m.tape, .8, .35, 6500)


@sound("LootLegendary", 3., .95)
def _(m):
    reward(m, (293.7, 440, 587.3), .1, .6, .5)
    for f in (293.7, 440, 587.3, 740, 880, 1174.7):
        m.add(pluck(2.4, f, .85, .9), .36, .36)
    m.add(thump(.8, 110, 36, .24), .35, 1.2)
    brass = sum(tone(np.full(int(2. * RATE), f), (1, .75, .55, .38, .25, .15)) for f in (146.8, 220, 293.7, 370))
    m.add(band(brass, 100, 1700) * swell(2., .12, 1.2), .35, .16)
    m.add(choir(2.4, (293.7, 370, 440, 587.3)) * swell(2.4, .18, 1.2), .35, 1.2)
    m.add(shards(m, 2.4, 60, 2300, 7000, .06, .4, .6), 0, .12)
    return room(m.tape, 1.2, .4, 6500)


@sound("ChestEmpty", 1.05, .7)
def _(m):
    m.add(ring(.3, [(150, 1, .06), (238, .8, .05), (391, .5, .03)]), .02, .9).add(band(m.noise(.4), 200, 1600) * swell(.4, .15), .02, .5)
    for at, start, end in ((.24, 311, 294), (.5, 262, 196)):
        m.add(tone(glide(.4, start, end), (1, .5, .4, .2)) * swell(.4, .2, 1.1), at, .4)
    return m.tape


@sound("SacrificeRise", 4., .95)
def _(m):
    # Something old wakes up in the chest: a drone, a reversed breath, then a bell and voices that turn from minor to major
    t = clock(1.25)
    m.add(tone(np.full(len(t), 73.4) * (1 + .004 * np.sin(2 * np.pi * 5 * t)), (1, .6, .5, .3, .2)) * (t / 1.25) ** 1.8, 0, .7)
    m.add(moving_band(m.noise(1.25), glide(1.25, 260, 3600, .8), .5) * (t / 1.25) ** 2.6, 0, 1.6)
    m.add(choir(1.35, (146.8, 174.6, 220), (430, 850, 2300), .1) * swell(1.35, .8, 1.4), 0, 1.3)
    for i in range(4):
        m.add(thump(.25, 92, 42, .07), .1 + i * .3, .6 + .15 * i)
    m.add(bell(2.7, 146.8, 1.2), 1.25, .85).add(thump(1.1, 120, 30, .34), 1.25, 1.5)
    m.add(moving_band(m.noise(1.), glide(1., 2600, 240), .9) * fall(1., .25, .004), 1.25, 1.2)
    m.add(choir(2.5, (146.8, 220, 293.7, 370, 440)) * swell(2.5, .15, 1.2), 1.3, 1.7)
    for i, f in enumerate((587.3, 740, 880, 1174.7, 1480, 1760)):
        m.add(pluck(1.6, f, .5, .8), 1.42 + i * .09, .2)
    return room(m.tape, 1.4, .42, 5000)


@sound("SacrificeClaim", 2.6, .85)
def _(m):
    m.add(bell(2.5, 293.7, .9), 0, .55).add(thump(.7, 130, 38, .2), 0, 1.)
    m.add(choir(2.3, (293.7, 370, 440, 587.3)) * swell(2.3, .15, 1.3), .02, 1.4)
    m.add(moving_band(m.noise(1.1), glide(1.1, 900, 6000), .5) * swell(1.1, .3), .05, .6)
    for i, f in enumerate((880, 1174.7, 1480, 1760, 2349.3)):
        m.add(pluck(1.3, f, .4, .8), .12 + i * .075, .2)
    return room(m.tape, 1.1, .38, 6000)


# --- Output ------------------------------------------------------------------
# --- Sorrel the fox: import with Tools/unreal/import_fox.py -------------------
@sound("FoxHowl", 2.4)
def _(m):
    # A vixen's scream that opens into a howl, with a ghost of it above
    def call(seconds, low, high, rough):
        t = clock(seconds)
        n = len(t)
        f = np.concatenate([glide(seconds * .16, low, high, 2.), glide(seconds * .5, high, high * .94), glide(seconds * .34 + .1, high * .94, low * .8, .7)])[:n]
        f = f * (1 + .012 * np.sin(2 * np.pi * 5.3 * t) * np.minimum(1, t / .5)) * (1 + .02 * band(m.noise(seconds), 4, 14) * 10)
        voice = tone(f, (1, .75, .55, .30, .18, .10, .06))
        rasp = 1 + rough * np.exp(-t / .45) * np.sin(2 * np.pi * 61 * t + 3 * np.sin(2 * np.pi * 23 * t))
        return voice * rasp * np.minimum(1, t / .05) * swell(seconds, .3, .8)
    m.add(band(call(1.8, 330, 690, .7), 260, 3400, 1.2), 0, .55)
    m.add(band(call(1.55, 495, 1035, .4), 500, 4200, 1.2), .16, .17)
    m.add(moving_band(m.noise(1.6), glide(1.6, 1500, 800), .5) * swell(1.6, .2, 1.), 0, .5)
    m.add(growl(m, .5, 180, 120, 31, (520, 1150)) * swell(.5, .3), 0, .5)
    return room(drive(m.tape, 1.5), 2.4, .34)


@sound("FoxFire", 1.1, .85)
def _(m):
    t = clock(.95)
    m.add(moving_band(m.noise(.95), np.concatenate([glide(.18, 260, 1700), glide(.77, 1700, 320)]), .8) * swell(.95, .2, 1.3), 0, 2.2)
    m.add(band(m.noise(.95), 90, 700, 1.2) * swell(.95, .3, 1.2) * (.75 + .25 * np.sin(2 * np.pi * 19 * t)), 0, 1.3)
    m.add(thump(.35, 170, 60, .09), .02, .7).add(crackle(m, .9, 90) * swell(.9, .3, 1.), .08, .7)
    # The spirit in it: a short glassy breath
    m.add(tone(glide(.7, 880, 1320, 2.), (1, .3, .12)) * swell(.7, .25, 1.6), .06, .16)
    m.add(tone(glide(.7, 1110, 1660, 2.), (1, .2)) * swell(.7, .3, 1.6), .08, .09)
    return drive(m.tape, 1.2)


@sound("FoxVanish", 1.2, .75)
def _(m):
    m.add(moving_band(m.noise(.34), glide(.34, 400, 3200, .6), .6) * np.linspace(0, 1, int(.34 * RATE)) ** 2.5, 0, 1.5)
    m.add(thump(.3, 190, 55, .08), .32, 1.).add(band(m.noise(.7), 180, 2200, 1.2) * fall(.7, .16, .008), .32, 1.7)
    m.add(moving_band(m.noise(.75), glide(.75, 2600, 700), .5) * swell(.75, .15, 1.6), .34, .9)
    m.add(shards(m, .7, 16, 1400, 5200, .09, 0, .3), .36, .28)
    m.add(tone(glide(.5, 990, 520), (1, .4, .2)) * swell(.5, .15, 1.6), .33, .14)
    return room(m.tape, 1.2, .25)


def loudness(x):
    """RMS of the loudest 120 ms, without the rumble that small speakers drop."""
    y = band(x, 110, 9000) ** 2
    n = min(len(y), int(.12 * RATE))
    return float(np.sqrt(np.max(np.convolve(y, np.ones(n) / n, "valid"))))


def render(name):
    make, seconds, level = SOUNDS[name]
    x = np.asarray(make(Mix(name, seconds)), dtype=float)
    x = x - np.mean(x)
    if name in LOOPS:
        x = band(np.tile(x, 3), 28, 15000, 2)[len(x):2 * len(x)]
    else:
        x = band(x, 28, 15000, 2)
    # Match the loudness, then keep the peak below full scale.
    x *= .25 * level ** .7 / loudness(x)
    peak = np.max(np.abs(x))
    if peak > .9:
        x = np.where(np.abs(x) > .6, np.sign(x) * (.6 + .32 * np.tanh((np.abs(x) - .6) / .32)), x)
    n = min(len(x) // 4, int(.03 * RATE))
    if name not in LOOPS:
        x[-n:] *= np.linspace(1, 0, n)
        x[:48] *= np.linspace(0, 1, 48)
    with wave.open(str(OUT / f"SFX_{name}.wav"), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())
    spectrum = np.abs(np.fft.rfft(x)) ** 2
    centroid = np.sum(spectrum * np.fft.rfftfreq(len(x), 1 / RATE)) / np.sum(spectrum)
    print(f"SFX_{name:16s} {seconds:4.2f}s peak {np.max(np.abs(x)):.2f} loud {loudness(x):.3f} raw peak {peak:.2f} centre {centroid:5.0f} Hz")


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    for key in sys.argv[1:] or SOUNDS:
        render(key)
