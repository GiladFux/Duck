"""Build this set with build_loot_models.py -- --provisions."""
from math import cos, sin, pi, tau


def build(api):
    api.start('DownyNest')
    # A twig nest lined with down, holding one egg.
    api.lathe('wood',[(-30,20),(-22,38),(-8,46),(2,44),(-4,34),(-16,20)],n=11)
    for i in range(11):
        a=tau*i/11
        api.rod('amber' if i%2 else 'wood',(44*cos(a),44*sin(a),-14+4*(i%3)),
                (45*cos(a+.75),45*sin(a+.75),2-5*(i%2)),2.6,3)
    for i in range(6):
        a=tau*i/6+.3
        api.gem('ivory',(25*cos(a),25*sin(a),-3),(13,13,9))
    api.lathe('jade',[(-10,6),(0,15),(12,17),(26,12),(34,4)],n=9)
    for x,z in [(-6,14),(5,20),(3,6)]:
        api.gem('ivory',(x,-14.5,z),(3,3,3.5))
    api.plate('ivory',[(27,2),(38,14),(44,32),(37,30),(28,18)],3,-6)

    api.start('PuddleBoots')
    # A pair of rain boots in a splash.
    for s,lean in ((-1,0),(1,7)):
        y=s*17
        api.plate('gold',[(-16+lean,-26),(-15+lean,22),(9+lean,22),(8+lean,-6),(26+lean,-10),(33+lean,-19),(33+lean,-26)],22,y,bevel=2.4)
        api.plate('ink',[(-18+lean,-32),(-18+lean,-25),(35+lean,-25),(35+lean,-32)],25,y)
        api.box('orange',(-3+lean,y,24),(29,27,7))
        api.gem('ivory',(24+lean,y-6,-10),(4,3,4))
        api.gem('ivory',(24+lean,y+6,-10),(4,3,4))
    api.lathe('blue',[(-38,44),(-33,47),(-31,40)],n=12)
    for x,y,z in [(-42,-12,-18),(-34,20,-10),(46,14,-16),(50,-10,-22),(-46,6,-4)]:
        api.gem('cyan',(x,y,z),(5,5,8))

    api.start('BerryTart')
    api.lathe('amber',[(-24,28),(-20,32),(2,44),(6,42),(4,36)],n=12)
    # A crimped rim.
    api.loft('orange',[[((r-4*(i%2))*cos(tau*i/20),(r-4*(i%2))*sin(tau*i/20),z) for i in range(20)]
                       for z,r in [(0,46),(5,49),(9,45)]])
    api.lathe('ivory',[(2,37),(8,34),(12,20)],n=10)
    for i in range(5):
        a=tau*i/5+.35
        api.gem('red' if i%2 else 'purple',(21*cos(a),21*sin(a),16),(11,11,10))
    api.gem('red',(0,0,25),(12,12,12))
    for s in (-1,1):
        api.plate('jade',[(0,34),(s*9,42),(s*20,41),(s*11,34)],4,-2)

    api.start('EarlyWhistle')
    # A referee whistle with a wing and a pea inside.
    disc=[(-14+26*cos(tau*i/12),-6+26*sin(tau*i/12)) for i in range(12)]
    api.plate('gold',disc,30)
    api.plate('gold',[(-14,20),(46,20),(46,4),(8,-2)],24)
    api.plate('ink',[(2,22),(14,22),(8,8),(-2,10)],26)
    api.box('orange',(44,0,12),(8,27,19))
    for s in (-1,1):
        api.plate('ivory',[(-14+15*cos(tau*i/10),-6+15*sin(tau*i/10)) for i in range(10)],3,s*16)
        api.plate('cyan',[(-22,-8),(-30,12),(-46,28),(-34,26),(-42,40),(-24,28),(-10,10),(-6,-4)],3,s*19)
    api.gem('red',(6,0,20),(8,8,8))
    api.ring('steel',(-44,0,-12),9,2.4)

    api.start('GoldenYolk')
    # Half a shell with a jagged rim and a glowing yolk rising out of it.
    def rim(i,r,z):
        return (r*cos(tau*i/14),r*sin(tau*i/14),z+(9 if i%2 else -3))
    api.loft('ivory',[[(r*cos(tau*i/14),r*sin(tau*i/14),z) for i in range(14)] for z,r in [(-44,12),(-36,24),(-22,34)]]
             +[[rim(i,38,-4) for i in range(14)],[rim(i,33,-5) for i in range(14)],[(24*cos(tau*i/14),24*sin(tau*i/14),-20) for i in range(14)]])
    api.lathe('gold',[(-18,20),(-6,30),(8,33),(22,28),(32,16),(36,5)],n=12)
    api.gem('ivory',(-12,-22,20),(6,5,6))
    for i in range(4):
        a=tau*i/4+.6
        api.gem('amber',(40*cos(a),40*sin(a),26+8*(i%2)),(4,4,6))

    api.start('BrassSpyglass')
    # Three draws on one axis, eyepiece low and lens high.
    def at(t):
        return (.86*t,0,.51*t)
    for color,a,b,r in [('gold',-52,-46,11),('wood',-46,-18,8.5),('gold',-18,-13,12),('ink',-13,16,11.5),
                        ('gold',16,21,15.5),('wood',21,48,15),('gold',48,55,19)]:
        api.rod(color,at(a),at(b),r,9)
    api.gem('cyan',at(54),(9,15,15))
    api.gem('red',(2,-12,2),(5,4,5))
    api.gem('red',(2,12,2),(5,4,5))
