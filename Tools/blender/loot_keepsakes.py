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

    api.start('TollkeepersCoin')
    # Polygonal annulus with a real square perforation and raised inscriptions.
    for i in range(16):
        points = []
        for j in (i, i+1):
            angle = (j+2)*pi/8
            x, z = cos(angle), sin(angle)
            r = 15/max(abs(x),abs(z))
            points.extend([(r*x, r*z), (43*x, 43*z)])
        api.plate('amber', [points[k] for k in (0,1,3,2)], 11)
    api.ring('gold', (0,0,0), 43, 6)
    for sign in (-1,1):
        api.box('gold', (0,0,sign*17), (39,16,5))
        api.box('gold', (sign*17,0,0), (5,16,29))
        for axis in (0,1):
            x, z = sign*29*axis, sign*29*(1-axis)
            api.plate('ivory', [(x-6,z), (x,z-7), (x+6,z), (x,z+7)], 16)
        for opposite in (-1,1):
            x, z = sign*22, opposite*22
            api.plate('gold', [(x-5,z), (x,z-5), (x+5,z), (x,z+5)], 15)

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
