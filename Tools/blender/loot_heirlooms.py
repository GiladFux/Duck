"""Five relics. Build only this set with build_loot_models.py -- --heirlooms."""
from math import cos, sin, pi, tau


def build(api):
    api.start('GaleFan')
    # Zigzag depth folds the silk onto alternating sides of the ribs.
    def spoke(i, r):
        a = (i-5)*pi/13
        return (r*sin(a), 4*(-1)**i, r*cos(a))
    for i in range(10):
        for color, inner, outer in [('teal' if i%2 else 'cyan', 24, 69), ('jade', 69, 79)]:
            api.loft(color, [[(x,y+d,z) for j,r in [(i,inner),(i,outer),(i+1,outer),(i+1,inner)]
                              for x,y,z in [spoke(j,r)]] for d in (-1,1)])
    for i in range(11):
        api.rod('gold' if i%2==0 else 'teal', (0,0,0), spoke(i,81), 2.6, n=4)
    api.gem('gold', (0,0,0), (13,8,13))
    api.gem('teal', (0,-6,0), (7,5,7))
    api.rod('red', (0,0,-5), (-4,0,-22), 2.2, n=4)
    api.lathe('red', [(-33,7),(-19,3)], x=-4,n=6)

    api.start('GlassCrown')
    # Open circlet with seven graduated amethyst blades.
    for color, z, h, r in [('purple',0,18,42), ('gold',0,5,44), ('gold',15,4,44)]:
        api.loft(color, [[(x*cos(a),x*sin(a),v) for x,v in
                          [(38,z),(r,z),(r,z+h),(38,z+h)]]
                         for a in [tau*j/10 for j in range(10)]], loop=True)
    for i in range(-3,4):
        a = i*tau/7
        x,y = sin(a), -cos(a)
        h = [61,46,35,40][abs(i)]
        api.loft('violet' if i%2==0 else 'purple',
                 [[(x*r-y*u,y*r+x*u,z) for r,u in
                   [(d-w*.6,0),(d,w),(d+w*.6,0),(d,-w)]]
                  for z,d,w in [(16,40,12),(h*.65,44,16),(h,48,0)]])
        api.gem('cyan' if i==0 else 'pink',(43*x,43*y,12),(6,6,9))

    api.start('SpringDrum')
    api.lathe('red', [(-25,35),(0,39),(25,35)])
    for sign in (-1,1):
        api.lathe('gold', [(sign*21,41),(sign*28,41)])
        api.lathe('ivory', [(sign*27,38),(sign*30,37)])
    def peg(i):
        a = i*tau/16
        return (41*cos(a),41*sin(a),22*(-1)**i)
    for i in range(16):
        api.rod('ivory',peg(i),peg(i+1),1.8,n=4)
    for s in (-1,1):
        p = (32*s,6,58)
        api.rod('wood',(-22*s,-27,31),p,3,n=5)
        api.gem('orange',p,(10,10,10))

    api.start('AnchorBell')
    api.ring('gold',(0,0,78),12,4)
    api.lathe('blue', [(11,39),(26,30),(53,26),(64,20),(70,9)],n=12)
    api.lathe('gold',[(6,39),(10,43),(16,39)],n=12)
    api.lathe('gold',[(56,26),(61,24)],n=12)
    api.gem('amber',(0,0,4),(12,12,13))
    # Raised anchor on the bell skirt.
    api.plate('ivory',[(-2,54),(2,54),(2,46),(10,46),(10,42),(2,42),(2,29),
                       (10,33),(7,35),(17,39),(16,29),(13,31),(0,20),
                       (-13,31),(-16,29),(-17,39),(-7,35),(-10,33),(-2,29),
                       (-2,42),(-10,42),(-10,46),(-2,46)],15,-27)

    api.start('BriarMirror')
    api.ring('teal',(0,0,63),29,5)
    api.ring('gold',(0,0,63),24,2.5)
    api.plate('jade',[(24*cos(i*tau/12),63+24*sin(i*tau/12)) for i in range(12)],5)
    api.lathe('teal',[(-7,8),(8,5),(25,5),(35,10)],n=6)
    api.gem('gold',(0,0,0),(9,9,10))
    api.gem('pink',(0,0,33),(10,8,9))
    for s in (-1,1):
        for z,x in [(46,25),(66,30),(83,21)]:
            api.plate('jade',[(s*(x-3),z-6),(s*(x+9),z-1),(s*(x+14),z+13),
                              (s*(x+4),z+6),(s*(x-3),z+4)],7)
    api.plate('ivory',[(-7,81),(-4,72),(5,69),(-4,66),(-7,56),(-10,66),
                       (-18,69),(-10,72)],6)
