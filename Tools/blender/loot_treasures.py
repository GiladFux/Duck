"""Build this set with build_loot_models.py -- --treasures."""
from math import cos, sin, pi, tau
from mathutils import Vector


def build(api):
    api.start('MeteorBoot')
    api.plate('red', [(-23,6),(-23,53),(11,53),(9,26),(33,19),(39,12),(39,6)], 29, bevel=2)
    api.plate('ink', [(-24,0),(-24,9),(40,9),(39,1),(11,1),(0,5),(-7,0)], 32)
    api.plate('gold', [(20,7),(21,18),(34,20),(42,13),(42,7)], 32)
    api.box('gold',(-6,0,51),(39,34,9))
    api.box('orange',(-6,0,36),(34,31,6))
    for s in (-1,1):
        api.plate('orange',[(-6,12),(-37,15),(-49,26),(-36,25),(-54,41),(-39,36),
                            (-56,63),(-17,42),(-4,30)],6,s*17)
        api.plate('gold',[(-7,17),(-34,20),(-20,23),(-40,34),(-23,29),(-44,49),
                          (-14,35)],3,s*21)
        api.gem('ivory',(-7,s*22,24),(11,6,11))
        api.gem('red',(-7,s*26,24),(6,4,6))

    api.start('HoneyKey')
    # The handle and teeth share a diagonal axis.
    def turn(x,y,z):
        return (.8*x+.6*z,y,.8*z-.6*x)
    def tooth(points,depth,color):
        api.loft(color,[[turn(x,y,z) for x,z in points] for y in (-depth,depth)])
    tooth([(-5,-53),(5,-53),(5,19),(-5,19)],5,'gold')
    tooth([(2,-49),(21,-49),(21,-40),(13,-40),(13,-34),(20,-34),(20,-26),(2,-26)],4,'orange')
    tooth([(-10,-3),(10,-3),(10,5),(-10,5)],7,'amber')
    for cx,cz in [(0,15),(-12,36),(12,36)]:
        api.loft('gold',[[turn(cx+r*cos(a),y,cz+r*sin(a)) for r,y in
                          [(9,-4),(14,-4),(14,4),(9,4)]]
                         for a in [pi/6+i*tau/6 for i in range(6)]],loop=True)
        api.gem('orange' if cx else 'amber',turn(cx,0,cz),(12,8,12))
        api.gem('ivory',turn(cx-2,-7,cz+3),(2,2,3))

    api.start('FoxMask')
    api.plate('ivory',[(-41,46),(-14,30),(0,33),(14,30),(41,46),(35,10),(42,-5),
                       (24,-25),(0,-40),(-24,-25),(-42,-5),(-35,10)],18,bevel=2)
    for s in (-1,1):
        def mark(color,points,y):
            api.plate(color,[(s*x,z) for x,z in points],4,y)
        mark('red',[(18,23),(36,38),(31,11)],-10)
        mark('red',[(6,6),(20,14),(28,12),(19,9)],-10)
        mark('ink',[(6,-6),(17,1),(33,5),(26,-5),(16,-8)],-10)
        mark('gold',[(16,-5),(18,0),(20,-4),(18,-7)],-12)
        mark('red',[(11,-13),(37,-6),(28,-15),(16,-18),(29,-17),(18,-24)],-10)
    api.plate('red',[(0,29),(6,17),(0,6),(-6,17)],4,-10)
    api.loft('ivory',[[(0,-9,1),(14,-9,-21),(0,-9,-37),(-14,-9,-21)],
                      [(0,-24,-16),(6,-24,-20),(0,-24,-26),(-6,-24,-20)]])
    api.gem('ink',(0,-25,-20),(7,5,5))

    api.start('KingfisherBeak')
    # Kingfisher head in profile, with a beak as long as the rest of it.
    def bill(color, points):
        api.loft(color, [[(x,0,z+h),(x,-w,z),(x,0,z-h),(x,w,z)] for x,z,w,h in points])
    api.gem('blue', (22,0,6), (27,22,25))
    api.gem('ivory', (15,0,-15), (18,17,13))
    api.gem('orange', (27,0,-10), (22,20,14))
    bill('ink', [(4,6,14,8),(-24,1,8,5),(-66,-5,0,0)])
    bill('red', [(4,-5,12,6),(-22,-6,7,3.5),(-58,-7,0,0)])
    for x,z,tip in [(8,26,(24,48)),(22,28,(44,44)),(36,20,(58,32))]:
        api.plate('cyan', [(x-8,z-6),(x+9,z-9),tip], 9)
    api.plate('blue', [(30,-6),(50,-2),(62,-26),(40,-24)], 26)
    api.plate('cyan', [(38,-6),(48,-4),(55,-20),(44,-18)], 31)
    for s in (-1,1):
        api.gem('ivory', (9,s*17,12), (8,5,8))
        api.gem('ink', (7,s*20,12), (5,4,6))
        api.gem('ivory', (5,s*23,14), (2,2,2))

    api.start('MaestroLyre')
    # Curled horns over a round sound box, with a gem where the strings meet it.
    for s in (-1,1):
        arm=[(14,-22,8),(33,-6,8),(38,14,7),(29,32,6),(31,46,5),(43,50,3.5)]
        api.loft('gold',[[(s*(x+w),0,z),(s*x,w,z+w*.5),(s*(x-w),0,z),(s*x,-w,z-w*.5)] for x,z,w in arm])
        api.gem('pink',(s*44,0,50),(7,7,7))
    api.lathe('red',[(-52,12),(-44,27),(-28,29),(-18,14)],n=8)
    api.box('gold',(0,0,-52),(40,24,6))
    api.box('amber',(0,0,34),(70,11,8))
    for x in (-15,-5,5,15):
        api.rod('ivory',(x,0,-20),(x,0,34),1.7,3)
        api.gem('ivory',(x,0,40),(3.5,5,4))
    for s in (-1,1):
        api.gem('pink',(0,s*27,-35),(10,5,10))

    api.start('EvergreenBonsai')
    # Flat clouds of needles on a leaning trunk, in a shallow pot.
    api.box('ink',(0,0,-38),(62,40,13))
    api.box('gold',(0,0,-31),(70,47,4))
    for s in (-1,1):
        api.box('gold',(s*22,0,-46),(9,30,4))
    api.gem('teal',(0,0,-28),(27,17,6))
    trunk=[(-8,-28),(6,-10),(-7,8),(4,28)]
    for i,(a,b) in enumerate(zip(trunk,trunk[1:])):
        api.rod('wood',(a[0],0,a[1]),(b[0],0,b[1]),6-i*1.2,5)
    api.rod('wood',(4,0,-8),(28,3,2),3,4)
    api.rod('wood',(-6,0,8),(-27,-3,16),3,4)
    for x,y,z,r in [(29,3,6,17),(-28,-3,20,18),(4,0,36,23)]:
        api.gem('teal',(x,y,z-3),(r*1.04,r*.86,r*.36))
        api.gem('jade',(x-1,y,z+3),(r*.88,r*.74,r*.42))
    for x,y,z in [(-15,-14,38),(16,-13,42),(-35,-13,23),(35,-9,9)]:
        api.gem('gold',(x,y,z),(3.4,3.4,3.4))

    api.start('EchoArmory')
    # A blade with two ghost copies fanned out behind it.
    def sword(tilt,y,blade,guard,size):
        def turn(points):
            return [(size*(x*cos(tilt)+z*sin(tilt)),size*(z*cos(tilt)-x*sin(tilt))-22) for x,z in points]
        api.plate(blade,turn([(-6,0),(6,0),(7,46),(0,62),(-7,46)]),5,y)
        api.plate(guard,turn([(-17,-4),(17,-4),(20,3),(-20,3)]),9,y)
        api.plate('ink',turn([(-3.5,-21),(3.5,-21),(3.5,-4),(-3.5,-4)]),7,y)
        x,z=turn([(0,-25)])[0]
        api.gem(guard,(x,y,z),(6,6,6))
    sword(-.72,9,'violet','purple',.92)
    sword(.72,9,'cyan','blue',.92)
    sword(0,-3,'steel','gold',1.12)
    api.gem('cyan',(0,-10,-22),(6,4,6))

    api.start('Missing')
    # Placeholder for anything without a model: a pink and black block with a question mark on each side.
    for i in range(8):
        x,y,z=(1 if i>>k&1 else -1 for k in range(3))
        api.box('magenta' if x*y*z>0 else 'ink',(x*16,y*16,z*16),(32,32,32))
    for turns in range(4):
        def side(x0,x1,z0,z1):
            points=[]
            for y in (-36,-30):
                for x,z in ((x0,z0),(x1,z0),(x1,z1),(x0,z1)):
                    px,py=x,y
                    for _ in range(turns):
                        px,py=-py,px
                    points.append((px,py,z))
            api.loft('ivory',[points[:4],points[4:]])
        side(-12,12,15,23)
        side(4,12,1,15)
        side(-4,4,-9,1)
        side(-4,4,-23,-15)

    api.start('LuckyAbacus')
    for s in (-1,1):
        api.box('wood',(s*46,0,0),(8,13,78))
        api.box('wood',(0,0,s*35),(92,13,8))
        for t in (-1,1):
            api.box('gold',(s*45,0,t*34),(11,15,11))
    api.box('gold',(0,0,9),(84,12,4))
    for i in range(5):
        x=(i-2)*16
        api.box('gold',(x,0,0),(3,3,64))
        for z in [16 if i%2 else 26]+[-25+13*j+(12 if j>=i%3 else 0) for j in range(2)]:
            api.lathe('jade' if z<10 else 'teal',[(z-5,3),(z,8),(z+5,3)],x=x,n=4)
