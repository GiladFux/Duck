"""Chunky relics for Duck's shared pickup mesh exporter."""
from math import cos, pi, sin


def build(api):
    # Reflect outlines without reversing their winding.
    def mirror(points, side):
        return [(side * x, z) for x, z in points[::side]]

    def star(color, z, w, h, y, depth):
        api.plate(color, [(0, z-h), (.25*w, z-.25*h), (w, z),
                          (.25*w, z+.25*h), (0, z+h), (-.25*w, z+.25*h),
                          (-w, z), (-.25*w, z-.25*h)], depth, y=y)

    api.start('AetherPrism')
    # A long violet pavilion set into a shorter crown of cut glass.
    api.lathe('purple', [(0, 1), (61, 38), (65, 38)], n=8)
    api.lathe('violet', [(64, 38), (71, 36), (99, 2)], n=8)
    api.lathe('gold', [(62, 38), (65, 40), (68, 38)], n=8)
    for side in (-1, 1):
        # Facet ribs follow both tapers so the cyan face reads from either side.
        api.rod('cyan', (0, side*2, 4), (0, side*36, 65), 6, n=4)
        api.rod('ivory', (0, side*36, 65), (0, side*2, 97), 5, n=4)
        api.gem('cyan', (0, side*38, 65), (13, 7, 13))

    api.start('BastionSigil')
    rim = [(0, 0), (31, 29), (43, 62), (43, 86), (0, 100),
           (-43, 86), (-43, 62), (-31, 29)]
    api.plate('gold', rim, 24)
    api.plate('ink', [(x*.79, 52 + (z-52)*.81) for x, z in rim], 31)
    keep = [(-20, 36), (-8, 36), (-8, 48), (0, 54), (8, 48), (8, 36),
            (20, 36), (17, 56), (24, 62), (24, 76), (14, 76), (14, 67),
            (5, 67), (5, 76), (-5, 76), (-5, 67), (-14, 67), (-14, 76),
            (-24, 76), (-24, 62), (-17, 56)]
    api.plate('cyan', keep, 38)
    for side in (-1, 1):
        api.gem('gold', (0, side*16, 25), (6, 4, 6))
        for x in (-36, 36):
            api.gem('ivory', (x, side*12, 80), (4, 3, 4))

    api.start('ExecutionerSeal')
    seal = [(0, 0), (42, 34), (42, 79), (0, 100), (-42, 79), (-42, 34)]
    api.plate('amber', seal, 23)
    api.plate('red', [(x*.91, 52 + (z-52)*.91) for x, z in seal], 30)
    skull = [(-14, 25), (14, 25), (14, 39), (25, 46), (25, 68),
             (14, 79), (0, 83), (-14, 79), (-25, 68), (-25, 46), (-14, 39)]
    api.plate('ivory', skull, 42)
    for side in (-1, 1):
        api.plate('ink', mirror([(4, 48), (17, 53), (19, 63), (4, 58)], side), 45)
        api.box('ink', (side*5, 0, 30), (3, 44, 11))
    api.plate('ink', [(-4, 39), (4, 39), (0, 46)], 46)

    api.start('GoldenIdol')
    # Fox mask with high ears, a projecting muzzle and a chased brow.
    api.plate('amber', [(0, 0), (42, 38), (44, 100), (17, 84),
                        (-17, 84), (-44, 100), (-42, 38)], 36)
    for side in (-1, 1):
        api.plate('gold', mirror([(0, 1), (36, 39), (41, 94), (16, 79),
                                  (0, 78)], side), 43)
        api.plate('ink', mirror([(6, 46), (26, 53), (31, 69), (6, 61)], side), 46)
        api.gem('ivory', (0, side*22, 34), (17, 12, 12))
        api.gem('orange', (0, side*29, 39), (9, 8, 7))
        star('ivory', 69, 6, 11, side*22, 4)

    api.start('LotusWard')
    api.lathe('gold', [(0, 15), (5, 22), (14, 18)], n=8)
    api.lathe('ivory', [(9, 8), (48, 23), (72, 17), (100, 1)], n=8)
    # Stagger the inner and outer whorls; both have genuine radial depth.
    for i in range(6):
        angle = i*pi/3
        x, y = cos(angle), sin(angle)
        api.rod('pink', (7*x, 7*y, 12), (34*x, 34*y, 51), 14, n=5)
        api.lathe('pink', [(49, 13), (73, 1)], x=34*x, y=34*y, n=5)
        a = angle + pi/6
        api.rod('jade', (6*cos(a), 6*sin(a), 8),
                (51*cos(a), 51*sin(a), 28), 10, n=5)

    api.start('NovaEgg')
    api.lathe('amber', [(2, 13), (12, 31), (44, 39), (70, 31),
                        (88, 20), (98, 8), (100, 1)], n=10)
    api.lathe('orange', [(0, 14), (9, 32), (26, 40), (44, 40)], n=10)
    for i in range(6):
        angle = i*pi/3
        x, y = 32*cos(angle), 32*sin(angle)
        api.lathe('orange', [(38, 11), (59, 1)], x=x, y=y, n=5)
    for side in (-1, 1):
        star('ivory', 68, 17, 21, side*32, 7)
        api.gem('gold', (0, side*35, 68), (7, 5, 8))

    api.start('SoulChalice')
    api.lathe('gold', [(0, 29), (6, 29), (15, 9), (35, 7),
                       (43, 24), (56, 34), (69, 37), (69, 29), (57, 23)], n=10)
    api.lathe('amber', [(19, 8), (25, 14), (31, 8)], n=8)
    api.lathe('purple', [(52, 12), (63, 31), (67, 28)], n=10)
    api.lathe('violet', [(60, 12), (73, 21), (85, 14), (100, 1)], n=8)
    for side in (-1, 1):
        api.gem('purple', (0, side*32, 54), (10, 6, 11))
        api.gem('pink', (0, side*17, 79), (5, 4, 9))

    api.start('SunfireLantern')
    api.lathe('ink', [(0, 28), (8, 32), (15, 26)], n=8)
    api.lathe('gold', [(4, 33), (10, 33)], n=8)
    api.lathe('orange', [(10, 25), (61, 32)], n=8)
    api.lathe('gold', [(60, 39), (65, 39), (80, 13), (85, 12)], n=8)
    api.ring('amber', (0, 0, 87), 10, 3)
    for x in (-1, 1):
        for y in (-1, 1):
            api.rod('amber', (18*x, 18*y, 10), (24*x, 24*y, 62), 4, n=4)
    for side in (-1, 1):
        api.plate('ivory', [(-8, 20), (7, 20), (14, 29), (12, 40), (6, 34),
                            (0, 56), (-7, 37), (-13, 42), (-14, 29)], 10, y=side*28)
