"""Four animated-combat relic silhouettes. Export with build_loot_models.py -- --keepsakes."""
from math import cos, sin, pi


def build(api):
    # A curling breaker flows into the swept teeth, capped in pearl.
    api.start('RiptideComb')
    for i in range(-3, 4):
        x = i * 13
        z = 8 + i*i
        api.plate('cyan', [(x-5, 51), (x+5, 51), (x+5, z+12),
                           (x+1, z), (x-4, z+9)], 9, bevel=1 if i == 0 else 0)
    api.plate('teal', [(-48,42), (48,42), (48,62), (31,55), (14,58),
                       (0,70), (6,82), (23,85), (32,76), (23,70), (38,71),
                       (43,86), (25,99), (2,98), (-21,83), (-34,64), (-48,61)], 16, bevel=1)
    for face in (-1,1):
        api.plate('jade', [(-46,53), (-26,63), (-12,82), (10,93), (29,90),
                           (11,88), (-5,76), (-11,62), (7,53)], 3, face*8)
    api.box('gold', (0,0,47), (99,20,7))
    api.gem('ivory', (20,0,69), (10,10,10))

    api.start('CometFletching')
    # An arrow with a burning star for a head and three swept feathers.
    d, u = (cos(.72), sin(.72)), (-sin(.72), cos(.72))
    def at(along, across):
        return (along*d[0]+across*u[0], along*d[1]+across*u[1])
    def point(along, across=0, y=0):
        x, z = at(along, across)
        return (x, y, z)
    api.rod('wood', point(-46), point(30), 4)
    api.plate('orange', [at(*p) for p in [(8,0),(22,-19),(38,-13),(66,0),(38,13),(22,19)]], 13)
    api.plate('gold', [at(*p) for p in [(17,0),(26,-13),(38,-8),(59,0),(38,8),(26,13)]], 19)
    api.gem('ivory', point(35), (8,13,8))
    for side in (-1,1):
        api.plate('red', [at(a,side*b) for a,b in [(-8,3),(-24,25),(-66,31),(-50,16),(-58,3)]], 6)
        api.plate('orange', [at(a,side*b) for a,b in [(-15,4),(-28,19),(-54,23),(-44,12),(-50,4)]], 10)
        api.plate('gold', [at(a,side*b) for a,b in [(-22,4),(-30,12),(-42,14),(-38,4)]], 14)
        api.gem('gold', point(-6-side*8, side*27), (4,4,4))
    api.loft('amber', [[point(a, s, y) for a, y in ((-12,-3),(-28,-24),(-60,-27),(-50,-3))] for s in (-3,3)])
    api.lathe('ink', [(-50*d[1]-5,5),(-50*d[1]+3,5)], x=-50*d[0], n=8)

    api.start('HourglassPearl')
    for sign in (-1,1):
        api.lathe('purple', [(sign*38,29), (sign*43,36), (sign*49,30)], n=8)
        api.lathe('gold', [(sign*34,30), (sign*39,32)], n=8)
        api.lathe('violet', [(sign*4,5), (sign*25,22), (sign*34,22)], n=8)
        api.lathe('pink', [(sign*22,20), (sign*27,23)], n=8)
        api.rod('gold', (sign*29,0,-36), (sign*29,0,36), 3, n=5)
        api.gem('cyan', (sign*29,0,0), (5,6,9))
    api.gem('ivory', (0,0,0), (15,15,15))

    api.start('KingsKite')
    api.plate('gold', [(-37,66), (0,100), (37,66), (0,23)], 7, bevel=2)
    for sign in (-1,1):
        api.plate('red', [(0,95), (32*sign,66), (0,29)], 9)
        api.plate('orange', [(0,95), (32*sign,66), (0,66)], 10)
        api.plate('gold', [(0,57), (sign*15,60), (sign*19,75),
                           (sign*7,68), (0,79)], 13)
    api.gem('red', (0,0,65), (6,10,8))
    tail = [(0,0,27), (6,0,17), (21,0,15), (27,0,7), (21,0,-1)]
    for a,b in zip(tail,tail[1:]):
        api.rod('gold', a,b, 2.4, n=5)
    for x,_,z in (tail[1],tail[-1]):
        for sign in (-1,1):
            api.plate('red', [(x,z), (x+9*sign,z+6), (x+9*sign,z-6)], 5)
