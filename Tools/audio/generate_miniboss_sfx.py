#!/usr/bin/env python3
"""Render the miniboss sounds to AssetsStaging/Audio with the tools of generate_combat_sfx.py.

Needs numpy; Blender's own Python has it. Import with Tools/unreal/import_minibosses.py.
"""
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import numpy as np  # noqa: E402
import generate_combat_sfx as kit  # noqa: E402
from generate_combat_sfx import (band, choir, clock, crackle, drive, fall, glide, growl, moving_band, ring, room,  # noqa: E402
                                 shards, sound, swell, thump, tone)

kit.SOUNDS.clear()


def hold(seconds, rise, drop):
    """Rises, stays, fades. Times in seconds."""
    t = clock(seconds)
    return np.minimum(1, t / rise) * np.minimum(1, (seconds - t) / drop)


# --- Emberscale Elder: an old furnace of a throat ---
@sound("EmberscaleElder_Cry", 1.9)
def _(m):
    m.add(growl(m, .5, 62, 78, 19, (300, 760)) * swell(.5, .7, 1.2), 0, .6)
    m.add(growl(m, 1.35, 128, 58, 31, (520, 1250)) * hold(1.35, .06, .8), .38, 1.3)
    m.add(growl(m, 1.2, 190, 92, 43, (900, 2100)) * fall(1.2, .4, .04), .4, .6)
    m.add(band(m.noise(1.4), 500, 4200) * swell(1.4, .2, 1.4), .4, .35).add(crackle(m, 1.3, 55) * hold(1.3, .2, .6), .5, .5)
    return room(drive(m.tape, 1.6), .9, .3)


@sound("EmberscaleElder_Attack", 1.7)
def _(m):
    # A breath in, then a long roar of fire
    m.add(moving_band(m.noise(.38), glide(.38, 500, 2400), .6) * swell(.38, .85, 2), 0, .8)
    t = clock(1.3)
    flutter = .75 + .25 * np.sin(2 * np.pi * 13 * t + 3 * np.sin(2 * np.pi * 3.1 * t))
    m.add(moving_band(m.noise(1.3), glide(1.3, 1500, 420, 1.5), 1.1) * hold(1.3, .05, .7) * flutter, .36, 1.7)
    m.add(band(m.noise(1.3), 60, 260) * hold(1.3, .04, .8), .36, 1.5).add(growl(m, 1.1, 74, 52, 24) * hold(1.1, .05, .7), .36, .45)
    m.add(thump(.4, 130, 45, .12), .36, .8).add(crackle(m, 1.25, 80, 1200, 7000) * hold(1.25, .1, .6), .4, .8)
    return drive(m.tape, 1.4)


@sound("EmberscaleElder_Special", 1.6)
def _(m):
    # Dry skin tears open, then the husk fills with pressure
    for i in range(16):
        at = .02 + .5 * (i / 16) ** 1.4 + m.rng.uniform(0, .02)
        m.add(band(m.noise(.07), 700 + 90 * i, 5200) * fall(.07, .014, .0005), at, .5 + .05 * i)
    m.add(moving_band(m.noise(.7), glide(.7, 900, 3000), .5) * swell(.7, .7, 1.5), 0, .7)
    m.add(thump(.4, 150, 48, .1), .56, 1.1).add(moving_band(m.noise(.4), glide(.4, 2600, 500), .7) * fall(.4, .1), .56, 1.)
    m.add(tone(glide(1., 70, 165, .7), (1, .6, .4, .25)) * swell(1., .85, 1.6) * (.7 + .3 * np.sin(2 * np.pi * np.cumsum(glide(1., 7, 20)) / kit.RATE)), .58, .7)
    m.add(crackle(m, 1., 70) * swell(1., .8, 1.2), .58, .8)
    return room(drive(m.tape, 1.3), .5, .2)


# --- Glacier Tortoise: a deep horn inside cracking ice ---
@sound("GlacierTortoise_Cry", 2.2)
def _(m):
    for f, g in ((55, 1.), (82.5, .5), (110.6, .35)):
        m.add(tone(glide(1.9, f * .86, f, 3) * (1 + .006 * np.sin(2 * np.pi * 4.2 * clock(1.9))), (1, .7, .5, .32, .2, .12)) * hold(1.9, .16, 1.1), .04, .5 * g)
    m.add(growl(m, 1.5, 66, 48, 15, (260, 620)) * hold(1.5, .2, .9), .06, .7)
    m.add(shards(m, 1.8, 30, 1500, 6200, .045, .1, .5), 0, .3).add(band(m.noise(.06), 900, 6000) * fall(.06, .01), .1, .5)
    return room(drive(m.tape, 1.2), 1.4, .45, 2600)


@sound("GlacierTortoise_Attack", 1.4)
def _(m):
    # A stamp, then spikes that break the ground one after another
    m.add(thump(.6, 95, 32, .18), 0, 1.4).add(band(m.noise(.2), 100, 1100) * fall(.2, .05), 0, .9)
    for i in range(6):
        at = .14 + .12 * i
        root = 620 * 1.14 ** i
        m.add(ring(.35, [(root, .8, .07), (root * 1.61, .6, .05), (root * 2.74, .5, .04), (root * 4.3, .35, .02)]), at, .55)
        m.add(band(m.noise(.09), 1200, 8000) * fall(.09, .018, .0005), at, .9).add(thump(.16, 210, 80, .045), at, .55)
    m.add(shards(m, 1.1, 34, 2200, 8000, .03, .2, .4), .1, .45)
    return room(m.tape, .7, .25, 5000)


@sound("GlacierTortoise_Special", 1.7)
def _(m):
    # The shell slams shut and starts to grind in circles
    m.add(thump(.4, 150, 44, .11), 0, 1.3).add(ring(.6, [(188, .8, .16), (297, .6, .13), (471, .5, .09), (913, .3, .05)]), 0, .8)
    turn = 1.35
    spin = np.cumsum(glide(turn, 4, 13, .8)) / kit.RATE
    chop = .35 + .65 * (.5 + .5 * np.sin(2 * np.pi * spin)) ** 2
    m.add(moving_band(m.noise(turn), glide(turn, 700, 2100), .7) * chop * hold(turn, .2, .25), .3, 1.5)
    m.add(band(m.noise(turn), 90, 420) * chop * hold(turn, .2, .25), .3, 1.1)
    m.add(tone(glide(turn, 180, 520, .8), (1, .3, .5)) * chop * hold(turn, .3, .25), .3, .16)
    m.add(shards(m, 1.3, 24, 2400, 7000, .025, .2, .5), .3, .4)
    return drive(m.tape, 1.3)


# --- Moonblade Mantis: chitin clicks and singing silver ---
@sound("MoonbladeMantis_Cry", 1.6)
def _(m):
    for i in range(15):
        at = .55 * (1 - (1 - i / 15) ** 1.7)
        m.add(ring(.06, [(1300 + 60 * i, 1, .008), (2650 + 90 * i, .7, .006), (4300, .4, .004)]), at, .35 + .03 * i)
    t = clock(1.)
    shriek = glide(1., 1250, 720, 1.8) * (1 + .03 * np.sin(2 * np.pi * 37 * t))
    m.add(tone(shriek, (1, .5, .6, .3, .2)) * hold(1., .03, .6), .5, .45).add(tone(shriek * 1.498, (1, .4)) * fall(1., .3, .02), .5, .25)
    m.add(moving_band(m.noise(1.), shriek * 2.3, .35) * fall(1., .35, .02), .5, .9)
    m.add(ring(1.1, [(1864, .5, .5), (2793, .4, .4), (4186, .2, .25)]), .5, .22)
    return room(m.tape, 1.1, .35, 5500)


@sound("MoonbladeMantis_Attack", 1.05)
def _(m):
    # Two blades leave the arms and hum away
    for at, pitch in ((0, 1.), (.13, 1.19)):
        m.add(moving_band(m.noise(.34), np.concatenate([glide(.1, 900, 5200), glide(.24, 5200, 1300)]) * pitch, .5) * fall(.34, .1, .02), at, 1.5)
        m.add(ring(.8, [(1480 * pitch, .7, .28), (2217 * pitch, .5, .22), (3951 * pitch, .4, .14), (6100 * pitch, .2, .07)], .004), at + .03, .3)
        t = clock(.85)
        m.add(tone(glide(.85, 520 * pitch, 390 * pitch), (1, .5, .3)) * (.5 + .5 * np.sin(2 * np.pi * 15 * t + at * 9)) ** 2 * fall(.85, .3, .03), at + .04, .4)
    return room(m.tape, .6, .22, 6500)


@sound("MoonbladeMantis_Special", 1.6, .85)
def _(m):
    # Blades cross, then the light hangs in the air: a warning, not a blow
    m.add(band(m.noise(.03), 2000, 11000) * fall(.03, .005, .0003), 0, .9)
    m.add(ring(1.2, [(1175, .7, .5), (1760, .6, .45), (2637, .5, .3), (3520, .3, .2), (5274, .2, .1)]), 0, .55)
    t = clock(1.45)
    pulse = .6 + .4 * np.sin(2 * np.pi * 5.5 * t)
    m.add(choir(1.45, (587.3, 880.)) * hold(1.45, .15, .5) * pulse, .08, .3)
    m.add(tone(glide(1.45, 1174, 1190)) * pulse * hold(1.45, .2, .5), .08, .22).add(tone(glide(1.45, 293, 296), (1, .4)) * hold(1.45, .2, .5), .08, .3)
    return room(m.tape, 1.3, .4, 6000)


# --- Thunder Toad: a croak with weather behind it ---
@sound("ThunderToad_Cry", 2.)
def _(m):
    for at, seconds, low, high, gain in ((0, .34, 74, 96, .8), (.42, .75, 66, 104, 1.2)):
        t = clock(seconds)
        pulses = np.maximum(0, np.sin(2 * np.pi * np.cumsum(glide(seconds, 24, 38)) / kit.RATE)) ** 3
        voice = tone(glide(seconds, low, high, .7), (1, .9, .8, .7, .55, .4, .3, .2))
        m.add((band(voice, 230, 520) + .7 * band(voice, 560, 1150) + .5 * voice) * (.15 + pulses) * np.minimum(1, t / .02) * np.minimum(1, (seconds - t) / .08), at, 1.1 * gain)
    m.add(band(m.noise(1.5), 40, 320, 1) * swell(1.5, .25, 1.3), .5, 1.6).add(crackle(m, .5, 160, 1500, 9000) * fall(.5, .15), .5, .8)
    return room(drive(m.tape, 1.5), 1.2, .4, 1900)


@sound("ThunderToad_Attack", .85)
def _(m):
    # The tongue: a wet snap out, a slap, a stretchy pull back
    m.add(tone(glide(.14, 240, 980)) * swell(.14, .6, 1), 0, .7).add(moving_band(m.noise(.2), glide(.2, 700, 3600), .5) * swell(.2, .6), 0, 1.2)
    m.add(band(m.noise(.06), 500, 4200) * fall(.06, .012, .0005), .17, 1.5).add(thump(.2, 260, 82, .05), .17, 1.1)
    for i in range(4):
        m.add(tone(glide(.08, 300 + 60 * i, 640 + 90 * i)) * swell(.08, .4), .25 + .045 * i, .25)
    m.add(tone(glide(.45, 620, 130, 1.6), (1, .5, .25)) * (.7 + .3 * np.sin(2 * np.pi * 26 * clock(.45))) * hold(.45, .03, .25), .27, .55)
    m.add(moving_band(m.noise(.45), glide(.45, 2600, 500), .4) * fall(.45, .16, .02), .27, .7)
    return drive(m.tape, 1.4)


@sound("ThunderToad_Special", 2.)
def _(m):
    # The belly fills with charge, then lets go as thunder
    t = clock(.95)
    rise = (t / .95) ** 1.6
    m.add(tone(glide(.95, 62, 190, .7), (1, .7, .5, .4, .3, .2)) * (.6 + .4 * np.sin(2 * np.pi * np.cumsum(9 + 30 * rise) / kit.RATE)) * rise, 0, .7)
    m.add(crackle(m, .95, 130, 1800, 9500) * rise, 0, 1.4)
    m.add(band(m.noise(.05), 900, 12000) * fall(.05, .012, .0003), .95, 2.2).add(thump(.7, 150, 34, .2), .95, 1.7)
    m.add(moving_band(m.noise(1.), glide(1., 1900, 160, 1.8), 1.) * fall(1., .3, .003), .95, 2.)
    for at in (1.12, 1.27, 1.5):
        m.add(band(m.noise(.4), 50, 420) * fall(.4, .12, .02), at, 1.1)
    return room(drive(m.tape, 1.7), 1.1, .35, 2200)


if __name__ == "__main__":
    for key in sys.argv[1:] or kit.SOUNDS:
        kit.render(key)
