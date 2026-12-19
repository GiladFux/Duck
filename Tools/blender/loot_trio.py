"""Common combat relics. Build with build_loot_models.py -- --trio."""


def build(api):
    api.start('IronKnuckle')
    # Stepped cuff, knuckle plates and a folded thumb.
    api.plate('ink', [(-18,-22),(19,-22),(28,6),(27,22),(-29,22),(-28,0)], 29)
    api.plate('red', [(-23,-11),(19,-11),(27,13),(-29,13)], 33, bevel=2)
    api.plate('steel', [(-26,-39),(25,-39),(18,-16),(-19,-16)], 36, bevel=2)
    api.box('ink', (0,0,-29), (48,38,8))
    api.box('red', (0,0,-17), (44,39,7))
    api.gem('gold',(0,-20,-28),(9,4,9))
    for x,top in [(-22,33),(-7,38),(8,37),(23,31)]:
        api.plate('red',[(x-7,8),(x+7,8),(x+7,top),(x-7,top)],36,bevel=2)
        api.plate('steel',[(x-6,12),(x+6,12),(x+6,top-7),(x,top-3),(x-6,top-7)],6,-18)
    api.plate('red',[(11,1),(29,20),(41,10),(25,-11),(14,-10)],23,-10,2)
    api.plate('steel',[(14,1),(26,14),(37,6),(23,-8)],5,-22)

    api.start('SwiftSpool')
    # Two flanges flank the wound thread. The top has a recessed axle.
    for s in (-1,1):
        api.lathe('steel', [(s*18,26),(s*23,26),(s*26,22)])
        api.lathe('gold', [(s*20,27),(s*23,27)])
    api.lathe('ink',[(25,12),(28,12)],n=8)
    api.lathe('cyan',[(28,8),(29,8)],n=8)
    api.lathe('blue',[(-19,20),(19,20)])
    for z in (-13,-3,7):
        api.lathe('cyan',[(z,21),(z+3,21)])
    for s in (-1,1):
        api.plate('blue',[(s*x,z) for x,z in [(16,8),(57,19),(47,5),(34,2),
                  (47,1),(38,-9),(19,-13)]],10)
        api.plate('cyan',[(s*x,z) for x,z in [(19,6),(51,15),(44,8),(19,0)]],3,-6)
    thread = [(-15,-14,-18),(-6,-21,-7),(6,-21,7),(15,-14,18)]
    for a,b in zip(thread,thread[1:]):
        api.rod('ivory',a,b,2,n=4)

    api.start('HawksEye')
    # Green lens and cut-stone iris set into a winged gold bezel.
    api.ring('gold',(0,0,0),25,6)
    api.gem('teal',(0,0,0),(27,12,26))
    api.gem('jade',(0,-7,0),(22,11,21))
    api.gem('ink',(0,-16,0),(7,5,17))
    api.gem('ivory',(-6,-20,8),(4,3,4))
    for side in (-1,1):
        def wing(color, points, depth, y):
            api.plate(color,[(side*x,z) for x,z in points],depth,y)
        wing('amber',[(18,10),(48,22),(39,4),(32,2),(40,-1),(24,-13),(20,-23),(9,-28)],9,1)
        wing('gold',[(0,14),(18,25),(59,34),(48,19),(24,12),(10,8)],10,-9)
        wing('ivory',[(12,19),(51,30),(45,25)],3,-15)
        wing('gold',[(23,6),(45,12),(36,2),(21,-4)],7,-5)
    api.plate('gold',[(0,-39),(-10,-23),(0,-18),(10,-23)],15)
    api.plate('ivory',[(0,9),(-8,20),(0,35),(8,20)],7,-15)
