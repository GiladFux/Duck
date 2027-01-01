"""The Glacier Rook: a walking keep whose drawbridge is the bill of a duck, and the knight who hides inside it.
Run with Blender -b --factory-startup --python Tools/blender/build_rook.py [-- preview folder]
Import with Tools/unreal/import_giants.py. Every part has its origin at its joint, see giants_kit.py.
Colours: white snow, blue stone, red cloth; gold in small pieces; the light is cyan.
"""
import math
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from giants_kit import *  # noqa: E402,F403

snow = material("RookSnow", (.80, .88, .95), (1, 1, 1), rough=.8, fill=0.3)
pale = material("RookPale", (.43, .58, .76), (.62, .76, .9), rough=.7, fill=0.28)
stone = material("RookStone", (.20, .33, .53), (.36, .52, .74), rough=.7, fill=0.25)
deep = material("RookDeep", (.035, .075, .18), (.10, .18, .36), rough=.5, fill=0.2)
ice = material("RookIce", (.09, .46, .90), (.28, .74, 1), glow=.35, metal=.1, rough=.15)
light = material("RookLight", (.30, .88, 1), (.55, .95, 1), glow=3.2, rough=.1)
crack = material("RookCrack", (.10, .19, .34), (.2, .35, .55), glow=.001, rough=.4)   # The body lights it when the armour breaks
gold = material("RookGold", (.95, .50, .06), (1, .74, .25), metal=.3, rough=.35, fill=0.4)
cloth = material("RookCloth", (.50, .035, .075), (.72, .08, .12), rough=.9, fill=0.45)


def rim(radius, angle):
    a = math.radians(angle)
    return radius*math.cos(a), radius*math.sin(a)


# ---------------------------------------------------------------- The keep
# Joint at Z 110 of the whole. Octagon with a flat side to the front.
lathe([(-14, 122), (16, 160), (50, 160), (64, 138)], [deep, deep, stone], center=(-8, 0))
lathe([(60, 126), (110, 121), (150, 118), (176, 124)], [stone, stone, pale], center=(-8, 0))
for a in (45, 135, 225, 315):
    x, y = rim(130, a)
    block((x-8, y, 108), (48, 48, 132), stone, top=.72, bevel=9, rotation=(0, 0, a))
    block((x-8, y, 170), (46, 46, 20), gold, bevel=5, rotation=(0, 0, a))
for a, z in ((74, 88), (-106, 152), (102, 148), (-76, 82)):
    x, y = rim(114, a)
    block((x-8, y, z), (20, 46, 24), snow, bevel=5, rotation=(0, 0, a))
# A banner over the belly: a tower under three stars
sheet([(118, 46, 158), (120, 0, 158), (118, -46, 158), (122, 46, 96), (126, 0, 96), (122, -46, 96), (146, 44, 40), (150, 0, 40), (146, -44, 40),
       (160, 34, 6), (162, 0, -22), (160, -34, 6)], 7, cloth, 3)
block((120, 0, 162), (20, 116, 13), gold, bevel=4)
start = mark()
block((0, 0, 0), (8, 44, 11), gold, bevel=3)
block((0, 0, 23), (8, 26, 38), gold, top=.9, bevel=3)
for y in (-15, 0, 15):
    block((0, y, 48), (8, 10, 13), gold, bevel=2)
block((0, 0, 40), (8, 42, 8), gold, bevel=2)
turn(start, (0, 6, 0), (0, 0, 0), (126, 0, 82))
# Cracks at the corners of the belly. Dull until a wall breaks the armour.
for side in (1, -1):
    for y0, pts in ((62, [(66, -8), (94, 9), (120, -6), (146, 8)]),):
        limb([(111, side*(y0 + o), z, 6+3*(i % 2), 8) for i, (z, o) in enumerate(pts)], crack, 4)
    limb([(o-8, 119*side, z, 8, 6+3*(i % 2)) for i, (z, o) in enumerate(((66, 10), (100, -14), (124, 8), (150, -6)))], crack, 4)
# Open at the back: a heart of ice behind broken stones
block((-118, 0, 108), (34, 130, 140), deep, bevel=12)
crystal((-96, 0, 92), (-1, 0, .75), 168, 46, ice, light)
for y, z, l, r, dy, lift in ((-34, 84, 118, 30, -.55, .35), (36, 92, 124, 32, .6, .45), (-26, 140, 100, 26, -.5, 1.1), (30, 138, 84, 24, .45, 1.2), (-20, 60, 74, 22, -.4, -.2), (26, 58, 66, 20, .5, -.25)):
    crystal((-104, y, z), (-1, dy, lift), l, r, light, ice)
export("SM_Rook2_Tower")

# The head of the keep. Joint at Z 286.
lathe([(-6, 112), (6, 140), (112, 140)], [deep, pale], center=(-4, 0))
lathe([(108, 140), (136, 184), (164, 184)], [deep, snow], center=(-4, 0), cap=(None, deep))
for i in range(8):
    a = 45*i
    x, y = rim(152, a)
    block((x-4, y, 190), (58, 84, 62), pale, top=.94, bevel=9, rotation=(0, 0, a))
    block((x-4, y, 226), (66, 92, 20), snow, top=.84, bevel=7, rotation=(0, 0, a))
    x, y = rim(160, a+22.5)
    block((x-4, y, 150), (36, 30, 22), gold, bevel=5, rotation=(0, 0, a+22.5))
# Eyes: tall windows with a slanted upper edge, in gold frames, under a brow of snow that frowns
start = mark()
slab([(14, 46), (84, 46), (88, 112), (12, 84)], 16, gold, (126, 0, 0))
slab([(20, 52), (78, 52), (80, 103), (18, 80)], 18, light, (130, 0, 0))
block((138, 38, 66), (14, 17, 26), deep, bevel=4)
block((146, 52, 110), (56, 106, 28), snow, top=.8, bevel=8, rotation=(21, 0, 0))
mirror(start)
for side in (1, -1):
    limb([(20+o, 134*side, z, 8, 7+3*(i % 2)) for i, (z, o) in enumerate(((14, 12), (40, -14), (66, 16), (88, -6), (108, 10)))], crack, 4, (1, 0, 0))
# The upper bill: wide, thick and turned up at the end
limb([(106, 0, 40, 76, 28), (164, 0, 34, 88, 24), (230, 0, 20, 104, 17), (280, 0, 22, 98, 12), (302, 0, 33, 74, 7)], gold, 10, box=.72)
start = mark()
block((170, 30, 58), (30, 11, 9), deep, bevel=3, rotation=(0, 12, 12))
# Winches for the chains beside the bill
limb([(122, 98, 66, 26, 26), (122, 124, 66, 26, 26)], [deep], 8, (0, 0, 1))
block((122, 126, 66), (20, 9, 20), gold, bevel=4)
mirror(start)
# Icicles under the flare, none over the face
for i in range(3, 14):
    x, y = rim(164, 22.5*i)
    crystal((x-4, y, 128), (0, 0, -1), 34 + 17*(i*7 % 3), 10, ice, light)
export("SM_Rook2_Crown")

# The lower bill is a drawbridge. Joint at its hinge (106, 0, 14) of the head, closed it points forward.
limb([(0, 0, 0, 70, 13), (58, 0, -5, 80, 12), (126, 0, -11, 92, 10), (166, 0, -8, 80, 6)], gold, 10, box=.72)
for x in (28, 66, 104):
    block((x, 0, 5), (24, 124, 8), cloth, bevel=3)
block((70, 0, -18), (100, 20, 9), deep, bevel=3)
start = mark()
for k in range(5):
    t = k/4
    block((116 - 98*t, 96 + 6*t, 6 + 44*t), (19, 8 if k % 2 else 15, 15 if k % 2 else 8), deep, bevel=3, rotation=(0, 27, 0))
mirror(start)
export("SM_Rook2_Bridge")

limb([(0, 0, -4, 7, 7), (0, 0, 176, 6, 6)], gold, 6)
crystal((0, 0, 172), (0, 0, 1), 40, 16, light)
export("SM_Rook2_Pole")
sheet([(0, 0, 168), (0, 0, 92), (-76, 8, 158), (-76, 8, 98), (-168, -4, 129), (-168, -4, 127)], (0, -5, 0), cloth, 2)
export("SM_Rook2_Flag")

# Short and thick, with webbed feet of stone. Joint at Z 128.
limb([(0, 0, 16, 46, 44), (2, 0, -40, 42, 42), (2, 0, -78, 50, 50)], deep, 8, box=.8)
block((-2, 0, -66), (106, 98, 18), gold, bevel=6)
block((-2, 0, -96), (112, 104, 62), deep, top=.86, bevel=14)
for a in (-26, 0, 26):
    start = mark()
    block((66, 0, -112), (104, 40, 32), stone, top=(.75, .7), bevel=9)
    block((116, 0, -116), (22, 28, 22), snow, top=.7, bevel=6)
    turn(start, (0, 0, a))
export("SM_Rook2_Leg")

# Upper arm: joint at the shoulder, points down. A turret sits on it.
block((0, 0, 8), (118, 106, 78), pale, top=.84, bevel=16)
for x in (-32, 32):
    for y in (-28, 28):
        block((x, y, 56), (36, 34, 30), snow, top=.84, bevel=6)
block((0, 0, 42), (108, 96, 14), gold, bevel=4)
limb([(0, 0, -20, 34, 34), (0, 0, -106, 30, 30)], deep, 8)
export("SM_Rook2_Arm")
block((0, 0, 0), (66, 66, 66), gold, bevel=17)
limb([(0, 0, 0, 32, 32), (34, 0, -36, 40, 40), (66, 0, -62, 42, 42)], [stone, pale], 8)
block((76, 0, -66), (58, 68, 66), deep, bevel=15)
export("SM_Rook2_Forearm")

# A piece of rampart. Joint at the grip behind it.
slab([(-96, -126), (-50, -172), (50, -172), (96, -126), (102, 112), (102, 160), (64, 160), (64, 128), (22, 128), (22, 160), (-22, 160), (-22, 128),
      (-64, 128), (-64, 160), (-102, 160), (-102, 112)], 42, stone, (34, 0, 0))
slab([(-84, -120), (-45, -158), (45, -158), (84, -120), (89, 106), (-89, 106)], 16, deep, (58, 0, 0), gold, 13, 5)
for y in (-83, 0, 83):
    block((34, y, 164), (56, 46, 18), snow, top=.84, bevel=6)
# Blazon: the print of a duck's foot, in ice
start = mark()
for a in (-32, 0, 32):
    s2 = mark()
    block((0, 0, -46), (14, 24, 92), ice, top=.55, bevel=5)
    block((2, 0, -92), (18, 26, 26), light, bevel=6)
    turn(s2, (a, 0, 0))
slab([(-40, -62), (0, -78), (40, -62), (8, 4), (-8, 4)], 8, ice, (-2, 0, 0))
for i in range(start[0], len(verts)):
    verts[i] = Vector((verts[i].x, verts[i].y*1.3, verts[i].z*1.3))
turn(start, (180, 0, 0), (0, 0, 0), (70, 0, -72))
for pts in ([(-80, 96), (-50, 62), (-62, 30), (-24, 2), (-40, -34)], [(78, -98), (48, -70), (62, -34), (34, -8)], [(78, 92), (52, 70), (60, 46)]):
    limb([(73, y, z, 9 - i*1.7, 5) for i, (y, z) in enumerate(pts)], crack, 4, (0, 1, 0) if abs(pts[0][1]) < 90 else (0, 1, .01))
for y, z in ((-78, -112), (78, -112), (-82, 98), (82, 98)):
    block((66, y, z), (12, 15, 15), gold, bevel=4)
block((8, 0, 0), (30, 46, 70), deep, bevel=8)
export("SM_Rook2_Shield")

# ---------------------------------------------------------------- The knight
# Pelvis: joint at Z 172
block((0, 0, 4), (58, 74, 40), deep, top=1.1, bevel=12)
block((0, 0, 24), (66, 84, 15), gold, bevel=5)
block((34, 0, 24), (12, 26, 24), light, bevel=5)
for a in (38, -38, 80, -80, 125, -125, 180):
    x, y = rim(36, a)
    block((x, y*1.14, -20), (15, 38, 68), pale if abs(a) in (38, 125) else snow, top=.8, bevel=5, rotation=(0, -14, a))
sheet([(36, 17, 14), (36, -17, 14), (44, 20, -34), (44, -20, -34), (48, 15, -70), (48, -15, -70)], 6, cloth, 2)
export("SM_Rook2_Hips")

# Chest: joint at the waist, Z 200. Breastplate like the chest of a bird.
lathe([(-8, 30), (18, 34), (58, 54), (88, 50), (104, 28)], [deep, pale, snow, snow], 8, squash=1.16)
limb([(44, 0, 14, 10, 10), (64, 0, 48, 22, 15), (52, 0, 88, 20, 8)], snow, 8)
block((74, 0, 56), (12, 30, 30), gold, bevel=6, rotation=(45, 0, 0))
block((79, 0, 56), (12, 17, 17), light, bevel=4, rotation=(45, 0, 0))
for z in (20, 32):
    block((53 + (z-20)*.5, 0, z), (16, 50, 6), gold, bevel=2)
start = mark()
# Pauldrons are little towers
block((-4, 68, 86), (74, 64, 48), pale, top=.84, bevel=12, rotation=(-10, 0, 0))
block((-4, 72, 112), (76, 66, 12), gold, bevel=4, rotation=(-10, 0, 0))
for x in (-26, 18):
    for y in (54, 92):
        block((x, y, 124 + (54-y)*.17), (26, 24, 22), snow, top=.84, bevel=5, rotation=(-10, 0, 0))
mirror(start)
export("SM_Rook2_Chest")

# The helm: the horse of a chess set with the bill of a duck, far too big for him. Joint at the neck, Z 300.
limb([(-8, 0, -14, 20, 20), (-6, 0, 16, 26, 28)], deep, 8)
limb([(-18, 0, 4, 36, 34), (-18, 0, 54, 43, 48), (2, 0, 94, 40, 42), (34, 0, 104, 32, 24)], snow, 8, box=.78)
limb([(-18, 0, 2, 40, 38), (-18, 0, 16, 41, 40)], gold, 8, box=.78)
limb([(18, 0, 74, 34, 23), (58, 0, 62, 36, 17), (98, 0, 50, 42, 11), (122, 0, 51, 37, 8), (132, 0, 57, 26, 4)], gold, 10, box=.72)
limb([(12, 0, 46, 28, 12), (54, 0, 38, 30, 9), (96, 0, 33, 30, 6), (108, 0, 35, 22, 4)], gold, 10, box=.72)
start = mark()
block((62, 15, 77), (16, 6, 6), deep, bevel=2, rotation=(0, 16, 8))
slab([(-23, -14), (23, -12), (19, 17), (-23, 7)], 8, deep, (0, 0, 0))
slab([(-17, -9), (17, -8), (14, 11), (-17, 3)], 11, light, (1, 0, 0))
turn((len(verts)-16, 0), (0, 0, 74), (0, 0, 0), (20, 40, 82))
block((20, 37, 104), (62, 18, 14), pale, bevel=4, rotation=(0, 17, -14))
limb([(-18, 27, 104, 15, 14), (-28, 35, 140, 13, 10), (-24, 37, 182, 1, 1)], [snow, ice], 5)
mirror(start)
# The mane stands like a row of merlons
for x, z, a in ((26, 130, -20), (-6, 138, 4), (-38, 128, 30), (-62, 102, 56), (-74, 68, 78), (-76, 32, 92)):
    block((x, 0, z), (32, 24, 50), cloth, top=(.78, .7), bevel=6, rotation=(0, -a, 0))
export("SM_Rook2_Helm")

limb([(0, 0, 8, 20, 20), (0, 0, -60, 16, 16)], deep, 8)
block((0, 0, -32), (40, 40, 12), gold, bevel=4)
export("SM_Rook2_KnightArm")
block((0, 0, 0), (36, 36, 36), gold, bevel=10)
limb([(0, 0, -4, 18, 18), (0, 0, -24, 28, 28), (0, 0, -50, 23, 23)], [stone, pale], 8)
block((2, 0, -66), (42, 40, 38), deep, bevel=11)
export("SM_Rook2_Gauntlet")

# The lance. Joint in the grip, along +X. The guard is a small crown turned forward.
limb([(-98, 0, 0, 4, 4), (-88, 0, 0, 13, 13), (-60, 0, 0, 10, 10), (-20, 0, 0, 7, 7), (22, 0, 0, 7, 7)], [gold, deep, deep, deep], 8)
limb([(16, 0, 0, 52, 52), (30, 0, 0, 50, 50), (92, 0, 0, 20, 20)], [gold, pale], 8)
for i in range(8):
    y, z = rim(47, 45*i)
    block((8, y, z), (30, 20, 15), snow, bevel=4, rotation=(45*i, 0, 0))
limb([(88, 0, 0, 16, 16), (236, 0, 0, 11, 11)], [pale], 6)
for x in (124, 162, 200, 234):
    limb([(x, 0, 0, 17, 17), (x+11, 0, 0, 17, 17)], [gold if x == 234 else cloth], 6)
crystal((240, 0, 0), (1, 0, 0), 180, 17, ice, light)
for s in (1, -1):
    crystal((242, 0, 6*s), (1, 0, .5*s), 66, 9, ice, light)
export("SM_Rook2_Lance")

slab([(0, -62), (38, -14), (40, 42), (-40, 42), (-38, -14)], 13, pale, (0, 0, 0), gold, 8, 4)
for a in (-32, 0, 32):
    start = mark()
    block((8, 0, 24), (9, 9, 44), ice, bevel=3)
    turn(start, (a, 0, 0), (0, 0, 0), (0, 0, -20))
export("SM_Rook2_Heater")

# Legs: hip Z 168, knee 76 below, sole 92 further
limb([(0, 0, 6, 26, 27), (2, 0, -36, 25, 26), (2, 0, -74, 18, 18)], [deep, stone], 8)
export("SM_Rook2_Thigh")
block((10, 0, 2), (38, 42, 42), gold, top=.8, bevel=11)
limb([(0, 0, -6, 19, 19), (-4, 0, -32, 28, 29), (0, 0, -64, 19, 20)], [stone, pale], 8)
block((8, 0, -72), (66, 46, 26), deep, top=.84, bevel=8)
for a in (-22, 0, 22):
    start = mark()
    block((46, 0, -76), (46, 20, 17), gold, top=(.8, .7), bevel=5)
    turn(start, (0, 0, a))
# The blade he skates on
start = mark()
slab([(-38, -80), (66, -80), (84, -88), (72, -92), (-34, -92)], 8, light)
turn(start, (0, 0, -90))
export("SM_Rook2_Greave")

# Cape in two pieces, 84 and 96 long
sheet([(0, 42, 0), (-6, 0, 0), (0, -42, 0), (-10, 54, -84), (-20, 0, -84), (-10, -54, -84)], 6, cloth, 3)
block((-3, 0, 2), (18, 92, 16), gold, bevel=5)
export("SM_Rook2_CapeTop")
sheet([(0, 53, 2), (-5, 35, 2), (-9, 18, 2), (-10, 0, 2), (-9, -18, 2), (-5, -35, 2), (0, -53, 2),
       (-14, 62, -70), (-20, 41, -96), (-22, 21, -70), (-24, 0, -100), (-22, -21, -70), (-20, -41, -96), (-14, -62, -70)], 6, cloth, 7)
export("SM_Rook2_CapeLow")

# ---------------------------------------------------------------- What it leaves in the arena
# An ice wall 440 wide and 320 high, origin in the middle of its foot
for i, (y, w, h) in enumerate(((-168, 108, 262), (-58, 120, 316), (62, 126, 284), (172, 100, 326))):
    r = (-4, 3, -3, 5)[i]
    block((0, y, h/2 - 10), (92, w, h + 20), ice, top=(.74, .9), bevel=15, rotation=(0, 0, r))
    block((0, y, h - 2), (78, w*.9, 24), snow, top=.74, bevel=8, rotation=(0, 0, r))
for x, y, l, r, dx, dy in ((30, -120, 120, 28, .5, -.15), (30, 20, 96, 25, .6, .1), (28, 130, 140, 29, .45, .2), (-30, -60, 110, 26, -.5, .1), (-30, 90, 130, 28, -.5, -.1)):
    crystal((x, y, -10), (dx, dy, 1), l, r, ice, light)
block((0, 0, 8), (130, 444, 36), snow, top=.8, bevel=12)
export("SM_Rook2_Wall")
# A merlon that it spits out, origin in its middle
block((0, 0, 0), (96, 96, 92), pale, top=.9, bevel=14)
block((0, 0, 50), (102, 102, 24), snow, top=.84, bevel=8)
block((0, 0, -44), (104, 104, 15), gold, bevel=5)
export("SM_Rook2_Merlon")
finish("rook")

S = (1, 1, 1)
tower = [("Hips", None, None, (0, 0, 110), (0, 0, 0), S), ("Tower", "Hips", "SM_Rook2_Tower", (0, 0, 0), (0, 0, 0), S),
         ("Crown", "Tower", "SM_Rook2_Crown", (0, 0, 176), (0, 0, 0), S), ("Bridge", "Crown", "SM_Rook2_Bridge", (106, 0, 14), (0, 16, 0), S),
         ("Pole", "Crown", "SM_Rook2_Pole", (-70, 0, 164), (0, -8, 0), S), ("Flag", "Pole", "SM_Rook2_Flag", (0, 0, 0), (0, 0, 0), S)]
knight = [("Hips", None, "SM_Rook2_Hips", (0, 0, 172), (0, 0, 0), S), ("Chest", "Hips", "SM_Rook2_Chest", (0, 0, 28), (0, 6, 0), S),
          ("Helm", "Chest", "SM_Rook2_Helm", (4, 0, 100), (0, 0, 0), S), ("Cape", "Chest", "SM_Rook2_CapeTop", (-48, 0, 92), (0, 14, 0), S),
          ("Cape2", "Cape", "SM_Rook2_CapeLow", (-12, 0, -82), (0, 10, 0), S)]
for s, side in ((1, "L"), (-1, "R")):
    flip = (1, s, 1)
    tower += [("Leg"+side, "Hips", "SM_Rook2_Leg", (0, 80*s, 18), (0, 0, 8*s), S), ("Arm"+side, "Tower", "SM_Rook2_Arm", (0, 194*s, 146), (12*s, 0, 0), flip),
              ("Fore"+side, "Arm"+side, "SM_Rook2_Forearm", (0, 0, -106), (0, 0, 0), flip), ("Shield"+side, "Fore"+side, "SM_Rook2_Shield", (104, 0, -20), (-12*s, 0, 34*s), flip)]
    knight += [("Thigh"+side, "Hips", "SM_Rook2_Thigh", (0, 27*s, -4), (4*s, -12 if s < 0 else 8, 0), flip), ("Greave"+side, "Thigh"+side, "SM_Rook2_Greave", (0, 0, -76), (-4*s, 10 if s < 0 else 4, 0), flip),
               ("Arm"+side, "Chest", "SM_Rook2_KnightArm", (-2, 78*s, 76), (10*s, 10, 0), flip), ("Fore"+side, "Arm"+side, "SM_Rook2_Gauntlet", (0, 0, -62), (0, -70, 0), flip)]
knight += [("Lance", "ForeR", "SM_Rook2_Lance", (2, 0, -66), (0, 62, 0), S), ("Heater", "ForeL", "SM_Rook2_Heater", (0, 28, -36), (0, 90, 90), S)]
wall = [("Wall", None, "SM_Rook2_Wall", (0, 0, 0), (0, 0, 0), S), ("Merlon", None, "SM_Rook2_Merlon", (250, 0, 47), (0, 0, 20), S)]
shots = {}
for name, joints, far, mid in (("Keep", tower, 14.5, 2.6), ("Knight", knight, 11, 2.1)):
    for view, (x, y) in dict(a_front=(.97, -.22), b_left=(.1, .99), c_back=(-.9, .43), d_right=(.45, -.89)).items():
        shots[f"{name}_{view}"] = (joints, (x*far, y*far, mid*1.45), (0, 0, mid))
shots["Wall"] = (wall, (11, -5, 4), (0, 0, 1.4))
previews(shots, company=(330, 250))
