"""Offering bowls for the haven altar, one per rarity. Build with build_loot_models.py -- --sacrifices."""


def build(api):
    tiers = [('Common', 'steel', 'ivory', 'steel'), ('Rare', 'steel', 'cyan', 'blue'),
             ('Epic', 'gold', 'violet', 'purple'), ('Legendary', 'gold', 'ivory', 'gold')]
    for rank, (name, metal, core, flame) in enumerate(tiers):
        api.start(name + 'Sacrifice')
        # Footed bowl with a dark band
        api.lathe('ink', [(-40, 22), (-35, 24), (-30, 12), (-22, 8)])
        api.lathe(metal, [(-24, 9), (-12, 27), (-2, 34), (4, 36), (4, 31), (-6, 10)])
        api.lathe('ink', [(-11, 29), (-5, 33.5)])
        # The flame has the color of its rarity.
        hot = 'orange' if name == 'Legendary' else flame
        api.gem(hot, (0, 0, 18), (19, 19, 19))
        api.loft(hot, [[(x + dx, y, z) for dx, y in [(-r, 0), (0, -r), (r, 0), (0, r)]] for x, r, z in [(0, 16, 20), (3, 13, 36), (-3, 6, 50), (1, .5, 63)]])
        api.loft(core if name != 'Legendary' else 'gold', [[(x + dx, y - 9, z) for dx, y in [(-r, 0), (0, -r), (r, 0), (0, r)]] for x, r, z in [(0, 8, 14), (1, 8, 26), (-1, .5, 42)]])
        for side in (-1, 1):
            api.loft(hot, [[(side * x + dx, y, z) for dx, y in [(-r, 0), (0, -r), (r, 0), (0, r)]] for x, r, z in [(17, 9, 12), (23, 7, 24), (20, .5, 38)]])
        # One stone on the band per rank
        for i in range(rank + 1):
            x = (i - rank / 2) * 14
            api.gem(core, (x, -(33 ** 2 - x ** 2) ** .5 - 1, -8), (5, 4, 6))
        if rank >= 2:
            for side in (-1, 1):
                api.plate(metal, [(side * x, z) for x, z in [(30, -4), (48, 10), (56, 30), (45, 22), (38, 14), (31, 6)]], 7)
        if rank == 3:
            for side in (-1, 1):
                api.plate('amber', [(side * x, z) for x, z in [(28, -8), (52, -4), (60, 8), (46, 4), (30, 0)]], 6)
