"""Chunky, double-sided collectible charms for the pickup and icon exporter."""


def build(api):
    plate, gem, rod = api.plate, api.gem, api.rod

    api.start('AegisPlate')
    plate('steel', [(-34, 83), (-18, 94), (0, 78), (18, 94), (34, 83),
                    (25, 50), (30, 20), (0, 6), (-30, 20), (-25, 50)], 39, bevel=5)
    for side in (-1, 1):
        gem('ivory', (side*34, 0, 74), (25, 26, 23))
        rod('gold', (side*17, 0, 60), (side*52, 0, 67), 5)
        plate('gold', [(-28, 69), (0, 54), (28, 69), (25, 53),
                       (0, 36), (-25, 53)], 7, y=side*20)
        gem('cyan', (0, side*23, 56), (11, 7, 14))
    api.lathe('ink', [(14, 22), (19, 26), (24, 24)], n=8)

    # Split vanes and raised spines keep these legible at shallow angles.
    for name, body, vane, stem in (
            ('ChainFeather', 'blue', 'cyan', 'gold'),
            ('FrostQuill', 'teal', 'ivory', 'cyan'),
            ('PhantomFeather', 'purple', 'violet', 'gold')):
        api.start(name)
        plate(body, [(-29, 24), (-32, 43), (-24, 60), (-12, 58), (-18, 70),
                     (4, 86), (42, 96), (39, 73), (28, 59), (14, 55),
                     (24, 51), (8, 34), (-11, 26)], 17, bevel=3)
        rod(stem, (-42, 0, 5), (31, 0, 85), 6)
        for s in (-1, 1):
            plate(vane, [(-25, 25), (39, 93), (34, 70), (25, 61),
                         (6, 54), (19, 49), (4, 35)], 5, y=s*9)
            if name == 'ChainFeather':
                plate('ivory', [(4, 79), (20, 79), (5, 59), (20, 59),
                                (-15, 23), (-6, 48), (-20, 48)], 5, y=s*13)
        if name == 'FrostQuill':
            for x, z in ((0, 19), (17, 10), (-17, 10)):
                rod('cyan', (16-x, 0, 26-z), (16+x, 0, 26+z), 4)
            gem('blue', (16, 0, 26), (9, 13, 9))
        elif name == 'PhantomFeather':
            plate('ivory', [(12, 42), (18, 28), (31, 22), (18, 17),
                            (12, 2), (6, 17), (-7, 22), (6, 28)], 13, bevel=2)

    api.start('StarforgedCarbine')
    plate('ink', [(-47, 19), (-10, 59), (6, 53), (34, 82), (45, 71),
                  (8, 34), (12, 21), (0, 12), (-13, 29), (-35, 6)], 24, bevel=3)
    rod('steel', (-24, 0, 40), (31, 0, 95), 13, n=8)
    rod('gold', (21, 0, 85), (29, 0, 93), 16, n=8)
    for s in (-1, 1):
        gem('gold', (-6, 13*s, 49), (19, 10, 19))
        gem('cyan', (-6, 21*s, 49), (10, 6, 10))

    api.start('TempestQuiver')
    rod('blue', (-22, 0, 13), (0, 0, 56), 23, n=8)
    rod('gold', (-26, 0, 6), (-22, 0, 14), 22, n=8)
    rod('gold', (-3, 0, 51), (2, 0, 61), 27, n=8)
    for x, z in ((-11, 86), (19, 94), (44, 74)):
        rod('wood', (x*.38-6, 0, 43), (x, 0, z), 4)
        gem('cyan' if x == 19 else 'ivory', (x, 0, z), (10, 10, 15))
    for s in (-1, 1):
        plate('cyan', [(-10, 49), (-1, 45), (-11, 35), (-3, 32),
                       (-27, 19), (-17, 30), (-24, 34)], 7, y=s*22)

    for name, trim in (('ThundercladBlade', 'gold'), ('VoidfangEdge', 'violet')):
        api.start(name)
        rod('ink', (-39, 0, 9), (-10, 0, 38), 7)
        gem(trim, (-39, 0, 9), (10, 11, 10))
        if name == 'ThundercladBlade':
            plate('ivory', [(-30, 46), (18, 92), (46, 99), (39, 71), (-9, 25)],
                  18, bevel=4)
            for s in (-1, 1):
                plate('amber', [(-14, 38), (42, 95), (34, 72), (-7, 32)], 4, y=9*s)
        else:
            plate('purple', [(-30, 45), (2, 57), (27, 78), (42, 100), (40, 72),
                             (26, 51), (8, 37), (-8, 25)], 19, bevel=4)
            for s in (-1, 1):
                plate(trim, [(-16, 38), (12, 54), (34, 79), (21, 54),
                             (6, 42), (-9, 32)], 5, y=9*s)
        rod('gold', (-40, 0, 59), (7, 0, 12), 7)
        gem(trim, (-16, 0, 35), (16, 16, 16))
        for s in (-1, 1):
            gem('cyan' if trim == 'gold' else 'pink', (-16, s*13, 35), (8, 7, 9))

    api.start('VampiricFang')
    plate('ivory', [(-32, 91), (35, 91), (30, 61), (19, 38), (0, 20),
                    (-24, 9), (-5, 40), (-3, 62), (-29, 65)], 31, bevel=6)
    api.lathe('red', [(74, 34), (81, 39), (95, 38)], n=10)
    api.lathe('gold', [(90, 39), (98, 40)], n=10)
    api.lathe('red', [(3, 4), (11, 12), (20, 10), (37, 1)], x=22, n=7)
