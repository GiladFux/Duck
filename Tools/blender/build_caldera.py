"""The Caldera King: a mountain with the temper of a duck, a furnace in his belly and a crown of cooled lava.
Run with Blender -b --factory-startup --python Tools/blender/build_caldera.py [-- preview folder]
Import with Tools/unreal/import_giants.py. Every part has its origin at its joint, see giants_kit.py.
Colours: brown rock, black basalt, white ash; the bill is ochre; the light is lava.
"""
import math
import random
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from mathutils.bvhtree import BVHTree  # noqa: E402
from giants_kit import *  # noqa: E402,F403

brown = material("KingRock", (.20, .085, .055), (.36, .17, .10), rough=.8, fill=.42)
clay = material("KingClay", (.40, .19, .095), (.60, .34, .18), rough=.8, fill=.36)
basalt = material("KingBasalt", (.045, .035, .055), (.14, .10, .13), rough=.45, fill=.5)
ash = material("KingAsh", (.84, .77, .66), (1, .95, .86), rough=.9, fill=.26)
bill = material("KingBill", (.93, .40, .03), (1, .62, .15), rough=.5, fill=.35)
lava = material("KingLava", (1, .24, .015), (1, .55, .08), glow=4., rough=.3)
seam = material("KingSeam", (1, .20, .01), (1, .45, .05), glow=1.5, rough=.4)     # The body lights it with his anger
flame = material("KingFlame", (1, .16, .008), (1, .36, .03), glow=2.1, rough=.5)
eye = material("KingEye", (1, .72, .16), (1, .9, .5), glow=3.5, rough=.2)


def vein(points, width=9, depth=3.5, axis=None):
    """A crack with fire in it. The points are drawn onto the rock that is there already."""
    tree = BVHTree.FromPolygons([v * 100 for v in verts], faces)
    rows, last = [], None
    for a, b in zip(points, points[1:]):
        for k in range(3):
            at, normal, *_ = tree.find_nearest(Vector(a).lerp(Vector(b), k/3))
            rows.append((at, normal))
    at, normal, *_ = tree.find_nearest(Vector(points[-1]))
    rows.append((at, normal))
    ring, polys, n = [], [], len(rows)
    for i, (at, normal) in enumerate(rows):
        along = rows[min(i+1, n-1)][0] - rows[max(i-1, 0)][0]
        side = along.cross(normal).normalized()
        w = width*(1.12 - .9*abs(2*i/(n-1) - 1))
        ring += [at - side*w - normal*5, at + normal*depth, at + side*w - normal*5]
        if i:
            b = 3*i
            polys += [(b-3, b-2, b+1, b), (b-2, b-1, b+2, b+1)]
    add(ring, polys + [(0, 1, 2), (3*n-1, 3*n-2, 3*n-3)], seam)


# ---------------------------------------------------------------- Body
rock((0, 0, 4), (150, 168, 72), basalt, 3, 22, top=brown)
export("SM_CalderaKing_Hips")

# The belly is the widest place: a pear, not a wrestler.
rock((8, 0, 104), (206, 222, 168), brown, 5, 27, .17, 9, top=clay, low=basalt, steep=.45)
rock((-8, 0, 236), (176, 236, 104), clay, 11, 21, .20, 9, top=ash, low=brown, steep=.62)
for y, z, r, seed in ((178, 92, 62, 1), (-184, 120, 66, 2), (150, 20, 56, 8), (-142, 8, 52, 9)):
    rock((52, y, z), (r*1.1, r*.8, r), brown, seed, 18, top=clay, low=basalt)
# The furnace: a ring of basalt around a hole full of fire
lathe([(-26, 124), (6, 128), (20, 112), (20, 96), (-4, 92)], [basalt, basalt, basalt, basalt], sides=10, cap=(basalt, basalt))
turn((len(verts) - 50, 0), (0, 90, 0), (0, 0, 0), (192, 0, 74))
for a in range(0, 360, 60):
    r = math.radians(a + 30)
    block((214, 117*math.sin(r), 74 + 117*math.cos(r)), (26, 34, 30), clay, bevel=6, rotation=(-a-30, 0, 0))
for side in (1, -1):
    vein([(196, side*116, 176), (176, side*140, 204), (172, side*132, 232), (150, side*164, 262)])
    vein([(190, side*112, 40), (166, side*146, 14), (150, side*140, -16)], 7)
    vein([(60, side*226, 176), (40, side*236, 140), (52, side*228, 104), (20, side*236, 70)])
# A nest under the left shoulder, with an egg that is not his
for a in range(0, 360, 40):
    r = math.radians(a)
    block((-20 + 34*math.cos(r), 118 + 34*math.sin(r), 335), (15, 32, 15), bill, bevel=4, rotation=(18, 0, a))
rock((-20, 118, 342), (20, 20, 27), ash, 4, 22, .01, 3)
export("SM_CalderaKing_Torso")

# What burns inside, origin in its middle
rock((-4, 0, 0), (26, 92, 92), lava, 7, 30, .06, 4)
for y, z, r in ((22, 20, 34), (-30, -12, 38), (12, -42, 30), (-20, 42, 26)):
    rock((16, y, z), (18, r, r), eye, int(r), 14, .1, 3)
export("SM_CalderaKing_Core")

# Half of the furnace door, hinge at the outside, so it reaches inward (-Y for the left one)
arc = [(-98 + 96*math.sin(math.radians(a)), 96*math.cos(math.radians(a))) for a in range(0, 181, 30)]
slab([(y, z) for y, z in reversed(arc)], 22, basalt, (6, 0, 0), rim=clay, inset=13, lift=3)
for z, w in ((-46, 48), (0, 66), (46, 48)):
    block((21, -96 + w/2 + 6, z), (8, w, 15), seam, bevel=3)
block((22, -14, 0), (20, 26, 60), clay, bevel=6)
export("SM_CalderaKing_Door")

# The mountain on his back: one great crater and two small ones, in his way when he turns
def crater(x, y, height, radius, lean, sides, seed):
    """Ridges run down from the rim, with ash between them."""
    start = mark()
    chance = random.Random(seed)
    lathe([(-60, radius*1.3), (height*.18, radius*1.02), (height*.5, radius*.72), (height*.8, radius*.46), (height, radius*.36), (height*.97, radius*.24), (height*.78, radius*.16)],
          [basalt, brown, clay, ash, ash, basalt], sides, cap=(brown, lava))
    lathed = range(start[0], len(verts))
    for i in lathed:
        ring, k = divmod(i - start[0], sides)
        out = (1.16 if k % 2 else .88) + .1*chance.random()
        if ring < 5:
            verts[i] = Vector((verts[i].x*out, verts[i].y*out, verts[i].z + .01*height*(.1*chance.random() + (-.17 if ring == 3 and k % 2 else 0))))
    for i in range(3):
        a = seed + i*2.1
        vein([(math.cos(a)*radius*k, math.sin(a)*radius*k, height*h) for k, h in ((.38, .99), (.50, .8), (.66, .58), (.84, .34))], 11, 5)
    turn(start, lean, (0, 0, 0), (x, y, 0))


crater(-6, 0, 236, 150, (0, -16, 0), 10, 6)
crater(10, 138, 142, 100, (-20, -10, 0), 8, 14)
crater(6, -140, 116, 104, (22, -12, 0), 8, 25)
export("SM_CalderaKing_Peak")

# The curl of a drake, in basalt
limb([(20, 0, -8, 40, 30), (-40, 0, 0, 42, 30), (-96, 0, 30, 36, 26), (-118, 0, 84, 30, 22), (-92, 0, 128, 24, 18), (-46, 0, 128, 18, 14), (-34, 0, 96, 12, 10), (-54, 0, 82, 5, 5)],
     [basalt, basalt, brown, brown, clay, ash, ash], 6)
export("SM_CalderaKing_Tail")

# ---------------------------------------------------------------- Head
rock((20, 0, 44), (112, 138, 78), brown, 13, 20, .14, 8, top=clay, low=basalt)
for side in (1, -1):
    rock((66, side*96, 14), (58, 46, 50), clay, 20 + side, 18, top=ash, low=brown)
# Eyes, deep under brows that meet in the middle
start = mark()
block((126, 66, 62), (30, 78, 62), eye, top=(1, .8), bevel=7, rotation=(-16, 0, 14))
block((143, 54, 54), (10, 20, 34), basalt, bevel=3, rotation=(-16, 0, 14))
block((112, 76, 114), (78, 118, 42), ash, top=(.7, .86), bevel=10, rotation=(26, -8, 12))
block((102, 78, 97), (76, 112, 20), basalt, bevel=6, rotation=(26, -8, 12))
mirror(start)
block((126, 0, 74), (36, 40, 62), clay, top=.7, bevel=8)
# The upper bill: broad, chipped, turned up at the end
limb([(96, 0, 12, 84, 30), (146, 0, 8, 92, 24), (196, 0, -2, 100, 17), (232, 0, -3, 96, 14), (254, 0, 10, 66, 9)], bill, 8, box=.7)
for side in (1, -1):
    block((162, side*34, 31), (26, 13, 9), basalt, bevel=3, rotation=(0, 8, side*16))
block((214, -74, 8), (34, 30, 22), basalt, bevel=7, rotation=(0, 0, 24))
export("SM_CalderaKing_Head")

# Lower bill: juts out further than the upper one. That is where the temper sits.
limb([(-10, 0, -12, 82, 20), (56, 0, -24, 98, 21), (116, 0, -22, 112, 20), (160, 0, -8, 108, 18), (180, 0, 12, 84, 13)], [bill, bill, bill, clay], 8, box=.7)
limb([(0, 0, 2, 66, 8), (66, 0, -6, 80, 8), (134, 0, -2, 88, 8)], lava, 6)
for y, s in ((74, 1.), (-80, 1.25), (-34, .8)):
    block((164, y, 22), (26*s, 30*s, 44*s), ash, top=.5, bevel=6)
rock((110, 0, -48), (54, 50, 30), basalt, 31, 16)
export("SM_CalderaKing_Jaw")

# The crown: lava that ran over his head and froze. Spikes of every length, drops over the brow.
lathe([(-10, 112), (10, 124), (34, 118), (40, 98), (24, 88)], [basalt, basalt, clay, basalt], 9, center=(-4, 0), squash=1.08)
for i, (height, lean) in enumerate(((104, 10), (150, -4), (88, 12), (132, 2), (74, 16), (120, 4), (96, 12), (168, -2), (82, 9))):
    a = math.tau*i/9 + .35
    x, y = -4 + 106*math.cos(a), 114*math.sin(a)
    start = mark()
    limb([(0, 0, 14, 33, 21), (3, 0, height*.45, 26, 17), (1, 0, height*.8, 13, 10), (-3, 0, height, 2, 2)], [basalt, basalt, seam if i % 2 else lava], 5)
    turn(start, (0, lean, math.degrees(a)), (0, 0, 0), (x, y, 10))
for a, l in ((.25, 46), (-.5, 30), (1.0, 34), (-1.3, 52), (2.2, 40), (3.3, 58), (-2.4, 36)):
    x, y = -4 + 122*math.cos(a), 131*math.sin(a)
    limb([(x*.97, y*.97, 16, 17, 12), (x*1.02, y*1.02, -l*.5, 14, 11), (x*1.0, y*1.0, -l, 15, 12), (x, y, -l-12, 4, 4)], basalt, 6, (-math.sin(a), math.cos(a), 0))
for a in (.55, -.12, -.9, 1.7, 2.8, -1.9):
    x, y = -4 + 122*math.cos(a), 131*math.sin(a)
    rock((x, y, 22), (13, 13, 15), lava, 2, 12, .05, 3)
export("SM_CalderaKing_Crown")

# ---------------------------------------------------------------- Arms, drawn for the left side
rock((0, 12, 4), (100, 98, 94), clay, 40, 18, .20, 8, top=ash, low=brown, steep=.5)
rock((0, 0, -88), (64, 64, 76), brown, 41, 18, low=basalt)
limb([(-40, 62, 70, 34, 30), (-58, 92, 122, 20, 18), (-66, 104, 158, 4, 4)], [basalt, basalt], 5, (1, 0, 0))
limb([(30, 72, 62, 28, 24), (28, 104, 104, 15, 13), (24, 114, 128, 3, 3)], [basalt, basalt], 5, (1, 0, 0))
export("SM_CalderaKing_Arm")

# Forearms as big as his belly is round
rock((6, 6, -24), (66, 68, 50), brown, 50, 18, low=brown)
rock((14, 12, -112), (112, 116, 108), brown, 52, 22, .20, 9, top=clay, low=basalt, steep=.3)
lathe([(-196, 88), (-184, 104), (-164, 104), (-154, 90)], basalt, 8, center=(10, 6))
for z, x, r in ((-70, -6, 46), (-122, 10, 52)):
    start = mark()
    rock((0, 0, 0), (r, r*.55, r*.8), ash, int(z) + 200, 16, .15, 6, low=clay)
    turn(start, (-22, 0, 0), (0, 0, 0), (x, 112, z))
vein([(118, 30, -52), (128, 10, -84), (124, 34, -112), (118, 12, -146)])
vein([(108, -46, -84), (104, -66, -116), (100, -52, -146)])
vein([(-92, 40, -70), (-106, 18, -104), (-92, 40, -140)])
export("SM_CalderaKing_Forearm")

rock((4, 0, -52), (92, 92, 62), basalt, 60, 24, .08, 8, top=brown)
for i, y in enumerate((-66, -22, 22, 64)):
    block((66, y, -66), (66, 41, 78), basalt, top=(.9, .92), bevel=10, rotation=(0, 8, (i-1.5)*4), paint_top=clay)
    block((90, y, -30), (30, 32, 26), clay, bevel=7, rotation=(0, 20, 0))
block((52, -88, -44), (82, 40, 44), basalt, top=.85, bevel=9, rotation=(0, 0, 18))
vein([(-20, 84, -14), (4, 92, -44), (-14, 88, -74)])
export("SM_CalderaKing_Fist")

# What stays when he has torn one off
rock((0, 0, -6), (58, 58, 34), basalt, 70, 16)
rock((0, 0, -26), (44, 44, 26), lava, 71, 16)
for x, y, l in ((30, 20, 44), (-34, 8, 30), (4, -36, 52)):
    limb([(x, y, -14, 16, 14), (x*1.05, y*1.05, -14-l*.6, 11, 9), (x, y, -14-l, 2, 2)], basalt, 5)
export("SM_CalderaKing_Stub")

# ---------------------------------------------------------------- Legs
rock((0, 0, -30), (70, 72, 74), basalt, 80, 20, top=brown)
export("SM_CalderaKing_Leg")
rock((-4, 0, -2), (64, 64, 30), basalt, 81, 16)
start = mark()
for a in (-34, 0, 34):
    first = mark()
    limb([(10, 0, -8, 26, 20), (84, 0, -12, 27, 16), (126, 0, -15, 15, 10)], [bill, bill], 6)
    block((132, 0, -14), (28, 20, 20), basalt, top=.7, bevel=5)
    turn(first, (0, 0, a))
sheet([(20, 0, -14), (20, 1, -14), (88, 54, -20), (106, 0, -20), (20, 0, -14), (20, -1, -14), (106, 0, -20), (88, -54, -20)], (0, 0, -7), bill, 2)
export("SM_CalderaKing_Foot")

# ---------------------------------------------------------------- What he throws. Flat on top, for heroes to stand on.
rock((0, 0, 62), (142, 142, 82), brown, 90, 20, .12, 9, top=ash, low=basalt, steep=.7, flat=68)
vein([(128, 20, 96), (138, -4, 66), (124, 18, 34)])
vein([(-60, 118, 100), (-44, 130, 66), (-64, 112, 30)])
vein([(-50, -116, 92), (-72, -114, 58), (-54, -108, 26)])
export("SM_CalderaKing_Boulder")

def tongue(x, y, z, height, radius, lean, turned, tip=eye, low=lava):
    """One flame: fat below, a point that bends over"""
    start = mark()
    limb([(0, 0, 0, radius*.8, radius*.8), (lean*.15, 0, height*.28, radius, radius), (lean*.5, 0, height*.62, radius*.62, radius*.62), (lean, 0, height, 2, 2)], [low, low, tip], 6)
    turn(start, (0, 0, turned), (0, 0, 0), (x, y, z))


# The breath of the furnace, 1000 long along +X. The body stretches it as far as it reaches.
chance = random.Random(4)
limb([(0, 0, 0, 34, 34), (260, 0, 6, 62, 58), (560, 0, -4, 84, 76), (800, 0, 8, 92, 80), (920, 0, 0, 60, 52)], [eye, lava, flame, flame], 8)
for i in range(13):
    a, x = i*2.4, 170 + i*62
    start = mark()
    tongue(0, 0, 0, 150 + 80*chance.random(), 30 + i*1.6, 70, 0, lava, flame)
    turn(start, (0, 52, 0))
    turn(start, (math.degrees(a), 0, 0), (0, 0, 0), (x, 0, 0))
    for k in range(start[0], len(verts)):
        verts[k] += Vector((0, -math.sin(a), math.cos(a))) * (.0045*x*.10 + .22)
export("SM_CalderaKing_Flame")

# A crack that spouts: nine tongues along +X, 2540 long
for i in range(9):
    x = 60 + i*300 + 40*(chance.random()-.5)
    h = (150, 230, 175)[i % 3] + 50*chance.random()
    tongue(x, 0, -40, h + 40, 46, 26, i*130)
    for side in (1, -1):
        tongue(x + 46*side, 30*side, -40, h*.55 + 40, 30, 24, i*70 + side*60, lava)
    for k in range(4):
        a = k*1.57 + i
        block((x + 78*math.cos(a), 66*math.sin(a), 2), (52, 40, 34), basalt, top=.6, bevel=6, rotation=(20*math.sin(a), -20*math.cos(a), math.degrees(a)))
export("SM_CalderaKing_Spouts")
finish("caldera")

S, M = (1, 1, 1), "SM_CalderaKing_"
king = [("Hips", None, M+"Hips", (0, 0, 120), (0, 0, 0), S), ("Torso", "Hips", M+"Torso", (0, 0, 30), (0, 6, 0), S),
        ("Core", "Torso", M+"Core", (200, 0, 74), (0, 0, 0), S), ("Peak", "Torso", M+"Peak", (-86, 0, 262), (0, 0, 0), S),
        ("Tail", "Torso", M+"Tail", (-176, 0, 36), (0, 0, 0), S), ("Head", "Torso", M+"Head", (116, 0, 292), (0, 2, 0), S),
        ("Jaw", "Head", M+"Jaw", (100, 0, -8), (0, 8, 0), S), ("Crown", "Head", M+"Crown", (-4, 0, 118), (7, -5, 0), S)]
for s, side in ((1, "L"), (-1, "R")):
    flip = (1, s, 1)
    king += [("Door"+side, "Torso", M+"Door", (212, 98*s, 74), (0, 0, 0), flip), ("Arm"+side, "Torso", M+"Arm", (20, 246*s, 252), (24*s, -18, 0), flip),
             ("Fore"+side, "Arm"+side, M+"Forearm", (0, 0, -140), (-16*s, -14, 0), flip), ("Fist"+side, "Fore"+side, M+"Fist", (10, 6*s, -190), (-8*s, 26, 0), flip),
             ("Leg"+side, "Hips", M+"Leg", (0, 96*s, -6), (0, 0, 0), S), ("Foot"+side, "Leg"+side, M+"Foot", (14, 0, -84), (0, 0, 12*s), S)]
open_ = [(j[0], j[1], j[2], j[3], (0, 0, (105 if j[0].endswith("L") else -105)), j[5]) if j[0].startswith("Door") else j for j in king]
shots = {}
for view, (x, y) in dict(a_front=(.93, -.36), b_left=(.1, .99), c_back=(-.9, .43), d_right=(.5, -.86)).items():
    shots[f"King_{view}"] = (king, (x*19, y*19, 5.2), (0, 0, 3.))
shots["Open"] = (open_, (14, -4, 4), (0, 0, 2.8))
shots["Fire"] = ([("F", None, M+"Flame", (-500, 0, 150), (0, 0, 0), S), ("P", None, M+"Spouts", (-900, 200, 0), (0, 0, -20), (.7, 1, 1))], (15, -6, 6), (0, 0, 1))
shots["Boulder"] = ([("B", None, M+"Boulder", (0, 0, 0), (0, 0, 0), S)], (9, -5, 4), (0, 0, .8))
previews(shots, company=(430, 330), floor=(.20, .12, .10))
