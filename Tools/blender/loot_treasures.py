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

    api.start('ShardUrchin')
    api.gem('blue',(0,0,0),(34,34,34))
    for count,lat in [(1,pi/2),(7,.81),(10,0),(7,-.81),(1,-pi/2)]:
        for i in range(count):
            if count == 10 and i in (7, 8):  # Leave the face clear between the spines.
                continue
            a=i*tau/count
            v=Vector((cos(a)*cos(lat),sin(a)*cos(lat),sin(lat)))
            u=Vector((-sin(a),cos(a),0))
            w=v.cross(u)
            api.loft('cyan' if i%2==0 else 'teal',
                     [[v*r+d*width for d in (u,w,-u,-w)]
                      for r,width in [(20,7),(31,10),(53 if i%2==0 else 44,0)]])
    for s in (-1,1):
        api.gem('ink',(s*10,-28,3),(7,8,10))
        api.gem('ivory',(s*10,-35,6),(3,2,4))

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
