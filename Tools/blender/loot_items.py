"""Active item charms. The front and back carry the same gameplay symbol."""


def build(api):
    bolt = [(2, 49), (16, 49), (4, 34), (15, 34),
            (-11, 10), (-3, 26), (-15, 26)]
    cross = [(-6, 47), (6, 47), (6, 36), (17, 36), (17, 24), (6, 24),
             (6, 13), (-6, 13), (-6, 24), (-17, 24), (-17, 36), (-6, 36)]
    for name, body, rim, mark in (
        ('ElixirMending', 'jade', 'cyan', cross),
        ('BerserkTonic', 'red', 'pink', bolt),
    ):
        api.start(name)
        api.lathe(body, [(0, 21), (12, 35), (24, 39), (44, 39), (51, 34)], n=12)
        api.lathe(rim, [(50, 35), (58, 29), (66, 15), (78, 15)], n=12)
        api.lathe('gold', [(73, 18), (76, 22), (84, 22), (86, 19)])
        api.lathe('wood', [(85, 14), (96, 16), (99, 13)], n=8)
        for sign in (-1, 1):
            api.plate('ivory', mark, 9, y=38 * sign)

    api.start('CinderCenser')
    api.lathe('gold', [(0, 23), (5, 25), (14, 12)])
    api.lathe('ink', [(10, 15), (21, 32), (36, 42)])
    api.lathe('gold', [(32, 42), (37, 46), (42, 45), (43, 38)])
    for side in (-1, 1):
        api.rod('gold', (side*40, 0, 40), (side*26, 0, 74), 4)
        api.gem('gold', (0, side*34, 24), (11, 7, 12))
    api.lathe('red', [(42, 24), (54, 21), (68, 10), (76, 3)], n=7)
    api.plate('orange', [(-10, 42), (-18, 57), (5, 80), (0, 99), (18, 82),
                         (16, 68), (4, 58), (8, 42)], 18, bevel=2)

    api.start('GalewingTalisman')
    api.ring('gold', (0, 0, 86), 10, 4)
    for side in (-1, 1):
        wing = [(11, 61), (30, 77), (56, 86), (48, 65), (34, 57),
                (48, 59), (36, 43), (14, 28)]
        api.plate('ivory', [(x*side, z) for x, z in wing], 21, bevel=2)
        api.rod('cyan', (side*15, 0, 31), (side*35, 0, 43), 6)
    api.plate('gold', [(0, 0), (25, 42), (0, 83), (-25, 42)], 32, bevel=4)
    for side in (-1, 1):
        api.gem('jade', (0, side*15, 42), (16, 12, 26))

    api.start('JadeMirror')
    api.rod('gold', (-32, 0, 9), (-8, 0, 40), 9, n=8)
    api.gem('jade', (-34, 0, 8), (10, 10, 10))
    api.ring('gold', (8, 0, 60), 34, 7)
    api.rod('jade', (8, -7, 60), (8, 7, 60), 32, n=12)
    glint = [(8, 85), (14, 66), (31, 60), (14, 54),
             (8, 35), (2, 54), (-15, 60), (2, 66)]
    for side in (-1, 1):
        api.plate('ivory', glint, 6, y=side*8)

    for storm in (True, False):
        api.start('StormcallerBell' if storm else 'WindrunnerBell')
        api.ring('gold', (0, 0, 86), 10, 4)
        api.gem('gold' if storm else 'jade', (0, 0, 12), (14, 14, 14))
        api.lathe('blue' if storm else 'gold',
                  [(17, 40), (31, 32), (56, 31), (69, 26), (78, 13), (80, 7)], n=12)
        api.lathe('gold' if storm else 'amber', [(14, 44), (20, 44), (24, 38)], n=12)
        for side in (-1, 1):
            if storm:
                api.plate('ivory', [(x, z+17) for x, z in bolt],
                          10, y=side*31)
            else:
                breeze = [(-43, 49), (9, 49), (13, 54), (7, 64),
                          (19, 61), (25, 51), (15, 40), (-37, 40)]
                api.plate('ivory', breeze, 10, y=side*31)
                api.box('ivory', (-7, side*31, 31), (42, 10, 7))
