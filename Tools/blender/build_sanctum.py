"""Blender 4.2 background export of the Sanctum roster and climbing stones.

Meters, X forward. Negative Z on a limb is intentional: its origin is a joint.
The Unreal import script binds the same named slots to Duck's hit-flash materials.
"""
from math import cos, sin, pi
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).parent))
import build_new_enemies as art

palette = {
    'BossGold': (.85, .48, .10), 'BossObsidian': (.045, .04, .07),
    'WeaverRobe': (.12, .03, .24), 'WeaverArcane': (.72, .15, 1),
    'ChargerMagma': (1, .15, .014), 'ChargerBasalt': (.082, .056, .045),
    'ChargerArmor': (.22, .10, .07), 'ChargerHorn': (.74, .59, .39),
    'WraithRobe': (.38, .025, .04), 'BossCore': (.07, .83, 1),
    'RuinStone': (.20, .23, .32), 'RuinTrimGold': (.83, .48, .14),
    'BossStone': (.13, .13, .16), 'BossRuneFloor': (.57, .22, .04),
}
gold, ink, purple, violet = 'BossGold', 'BossObsidian', 'WeaverRobe', 'WeaverArcane'
fire, rock, plate, ivory, ruby = 'ChargerMagma', 'ChargerBasalt', 'ChargerArmor', 'ChargerHorn', 'WraithRobe'
parts = []
sides = (-1, 1)


def material(name):
    return art.make_mat('M_' + name, (*palette[name], 1))


def ball(m, center, radii, angle=0, smooth=False):
    parts.append(art.add_part('ico', center, (angle, 0, 0), radii, material(m), segments=2 if smooth else 1, smooth=smooth))


def band(m, center, r, thickness, vertical=False, scale=(1, 1, 1)):
    parts.append(art.add_part('torus', center, (0, pi/2 if vertical else 0, 0), scale,
                              material(m), radius=r, depth=thickness, segments=20, minor_segments=4))


def spine(m, *points, n=6, squash=1):
    parts.append(art.build_tube_along_spine([p[:3] for p in points], [p[3] for p in points],
                                           mat=material(m), segments=n, aspect_y=squash, sharp_angle_deg=42))


def tier(m, *sections, n=10, flute=0):
    rings = [art.make_ellipse_ring((x, 0, z), rx, ry, segments=n, flute_amp=flute, flute_count=n//2)
             for z, rx, ry, x in sections]
    parts.append(art.build_loft(rings, mat=material(m), subsurf=0, sharp_angle_deg=34))


def export(name):
    art.join_and_export(parts, 'SM_' + name, shift_min_z=False)
    parts.clear()
    art.clear_scene()


def eclipse():
    # Black sun aureole, embroidered bell mantle, gilded owl mask and crossed pinions.
    band(gold, (-.18, 0, 1.71), .62, .039, True)
    band(violet, (-.18, 0, 1.71), .54, .015, True)
    for i in range(12):
        t = i*pi/6
        ball(gold, (-.18, .67*sin(t), 1.71+.67*cos(t)), (.05,.048,.125), -t)
    tier(purple, (.02,.48,.61,-.18), (.24,.38,.49,-.09), (1.04,.18,.22,0),
         (1.49,.28,.37,0), (1.69,.17,.17,0), n=16, flute=.12)
    tier(gold, (.03,.50,.63,-.18), (.095,.47,.594,-.15), n=16, flute=.12)
    tier(ink, (.61,.30,.38,-.03), (1.06,.20,.24,0), (1.55,.33,.44,0),
         (1.7,.18,.2,0), n=12)
    band(gold, (0,0,1.08), .23,.043,scale=(.94,1.17,1))
    ball(purple, (0,0,1.89), (.26,.27,.36), smooth=True)
    ball(ink, (.155,0,1.87), (.176,.229,.283), smooth=True)
    spine(gold, (.31,0,2.12,.067), (.34,0,1.92,.048), (.36,0,1.66,.004))
    for s in sides:
        ball(violet, (.309,s*.10,1.90), (.04,.092,.034), s*.4)
        spine(gold,(.30,0,1.91,.03),(.245,s*.19,2,.066),(.08,s*.37,2.31,.006))
        spine(ivory,(.29,s*.17,1.92,.052),(.25,s*.14,1.76,.05),(.27,s*.06,1.67,.003))
        spine(purple,(0,s*.25,1.53,.18),(.03,s*.48,1.35,.13),(.24,s*.66,1.01,.19),
              (.13,s*.69,.60,.02),squash=.72)
        spine(gold,(.28,0,1.34,.035),(.20,s*.34,1.56,.09),(-.10,s*.68,1.77,.011))
        spine(gold,(.24,0,1.07,.012),(.31,s*.14,.74,.035),(.34,s*.29,.13,.006))
        ball(ink,(.35,s*.67,1.02),(.09,.12,.14))
        ball(violet,(.43,s*.69,1.21),(.067,.067,.105))
        for j in range(3):
            spine(ink,(-.19,s*.12,1.49,.126),(-.28,s*(.6+j*.06),1.46-j*.18,.15),
                  (-.52,s*(1.12-j*.14),1.81-j*.38,.004),squash=.42)
    ball(violet,(.33,0,1.42),(.086,.104,.184))
    export('BossEclipse')


def caldera():
    # Broad basalt giant with a glowing furnace cavity, ridged face and a crown of swept horns.
    tier(rock,(.84,.49,.64,0),(1.4,.67,.81,0),(2.21,.65,1.06,.03),(2.97,.80,1.56,0),
         (3.37,.57,.92,-.12),n=12)
    tier(ruby,(.58,.64,.98,-.14),(1.45,.68,.84,0),(1.61,.59,.78,0),n=14,flute=.10)
    band(gold,(0,0,1.48),.72,.09,scale=(1,1.25,1))
    ball(ink,(.26,0,3.53),(.57,.58,.68),smooth=True)
    band(gold,(.79,0,2.51),.48,.09,True)
    ball(fire,(.81,0,2.51),(.17,.41,.47),smooth=True)
    for i in range(8):
        angle = i*pi/4
        ball(ink,(.91,.405*sin(angle),2.51+.405*cos(angle)),(.115,.148,.21),-angle)
    for s in sides:
        spine(rock,(0,s*.57,1.32,.50),(.11,s*.62,.75,.43),(-.03,s*.68,.28,.35),n=8)
        ball(plate,(.14,s*.68,.255),(.64,.46,.27))
        band(gold,(0,s*.68,.46),.38,.07)
        ball(plate,(.48,s*.62,.86),(.21,.38,.39))
        spine(gold,(.37,s*.56,1.66,.08),(.53,s*.94,2.18,.09),(.34,s*1.45,3.05,.14))
        for j in range(3):
            z=1.92+j*.45
            spine(plate,(.62,s*.36,z,.18),(.46,s*(.82+.18*j),z+.24,.31),
                  (.11,s*(1.17+.23*j),z+.60,.023),squash=.75)
            spine(fire,(.68,s*.32,z-.08,.052),(.62,s*(.82+.18*j),z+.08,.038),(.29,s*(1.10+.2*j),z+.45,.012))
        spine(ivory,(.12,s*.36,3.75,.209),(.2,s*.88,3.99,.165),(.11,s*1.16,4.36,.122),
              (-.18,s*1.18,4.78,.009),n=8)
        spine(gold,(.57,s*.19,3.97,.105),(.39,s*.39,4.23,.08),(.19,s*.52,4.59,.005))
        ball(fire,(.772,s*.215,3.58),(.082,.19,.072),s*.31)
        spine(plate,(.84,0,3.65,.09),(.73,s*.39,3.78,.14),(.41,s*.68,3.99,.012))
        spine(ivory,(.72,s*.34,3.07,.087),(.92,s*.39,3.24,.07),(1,s*.35,3.46,.008))
    spine(gold,(.72,0,3.84,.12),(.63,0,4.19,.14),(.42,0,4.68,.005))
    ball(plate,(.69,0,3.15),(.24,.40,.23))
    ball(fire,(.90,0,3.30),(.07,.29,.041))
    export('BossCaldera')
    spine(rock,(0,0,0,.55),(-.25,0,-.88,.38),(.08,0,-1.62,.53),n=9)
    ball(plate,(0,0,.06),(.68,.73,.74),smooth=True)
    for s in sides:
        spine(rock,(0,s*.30,.34,.32),(-.12,s*.61,.66,.22),(-.29,s*.84,1.01,.01))
    for z in (-1.02,-1.29,-1.56):
        band(gold if z != -1.29 else fire, (z*.60+.74,0,z),.53,.084)
    ball(ink,(.30,0,-1.88),(.63,.58,.52),smooth=True)
    for j in range(-1,2):
        ball(plate,(.71,j*.31,-1.96),(.25,.22,.38))
        ball(fire,(.904,j*.31,-1.9),(.065,.096,.14))
    export('Caldera_Fist')


def wilds():
    cyan = 'BossCore'
    tier(purple,(.01,.044,.065,-.10),(.48,.17,.20,0),(.78,.205,.24,0),(.94,.11,.13,0))
    for z,r in ((.38,.155),(.50,.19),(.64,.21)):
        band(gold,(0,0,z),r,.021)
    ball(ivory,(.02,0,.93),(.20,.22,.23),smooth=True)
    ball(ink,(.145,0,.94),(.132,.195,.155))
    for s in sides:
        ball(cyan,(.243,s*.103,.946),(.055,.062,.087),s*.43)
        spine(gold,(0,s*.09,1,.033),(.01,s*.17,1.16,.023),(.066,s*.32,1.26,.004))
        spine(gold,(.13,s*.14,.78,.056),(.29,s*.27,.60,.034),(.35,s*.36,.77,.008))
        spine(purple,(0,s*.10,.51,.08),(-.08,s*.23,.21,.06),(-.30,s*.38,.03,.007))
    ball(cyan,(.214,0,.73),(.052,.09,.127))
    export('EnemyMoth')
    for s, suffix in [(1,'L'),(-1,'R')]:
        # Overlapping tapered lobes, bordered eyespots and a pair of silk streamers.
        for j in range(5):
            y=(1.03-.097*j)*s
            z=.79-j*.30
            spine(ink if j%2 else purple,(0,0,0,.084),(-.03,y*.60,z*.43,.207),
                  (-.13,y,z,.026),squash=.16,n=8)
            spine(gold,(.03,0,0,.014),(.035,y*.53,z*.48,.022),(-.115,y,z,.009),n=4)
        for y,z,r in ((.67,.27,.152),(.41,-.16,.089)):
            for x,m,k in ((.032,gold,1),(.052,ink,.80),(.071,cyan,.51)):
                ball(m,(x,y*s,z),(.029,r*k,r*k*1.18))
        spine(violet,(-.10,.44*s,-.19,.051),(-.29,.69*s,-.51,.048),(-.44,.57*s,-.83,.009))
        export('Moth_Wing'+suffix)

    spine(rock,(-.68,0,.72,.166),(-.44,0,.71,.27),(-.07,0,.73,.23),
          (.39,0,.76,.329),(.56,0,.94,.236),n=9)
    spine(rock,(-.55,0,.78,.09),(-.86,0,.658,.123),(-1.14,0,.723,.14),(-1.35,0,1.07,.013))
    spine(fire,(-.77,0,.72,.036),(-1.13,0,.85,.038),(-1.29,0,1,.008))
    ball(plate,(.59,0,.93),(.25,.218,.242),smooth=True)
    spine(rock,(.63,0,.916,.167),(.892,0,.845,.106),(.964,0,.875,.058))
    for s in sides:
        spine(ink,(.52,.107*s,1.02,.111),(.46,.15*s,1.15,.083),(.38,.225*s,1.345,.005))
        spine(fire,(.577,.124*s,1.064,.046),(.48,.177*s,1.20,.009))
        ball(fire,(.748,.126*s,.974),(.068,.039,.042))
        spine(ivory,(.85,s*.097,.837,.024),(.86,s*.09,.752,.002))
        spine(gold,(.72,.168*s,.94,.03),(.59,.218*s,1.014,.033),(.43,.21*s,1.048,.004))
        for j in range(3):
            x=.36-j*.17
            spine(ruby,(x,.18*s,.80,.116),(x-.12,.21*s,1.004,.137),(x-.32,.28*s,1.19,.004))
            spine(fire,(x,.287*s,.78,.025),(x-.12,.306*s,1.004,.029),(x-.31,.29*s,1.185,.002))
    ball(gold,(.47,0,.60),(.10,.111,.141))
    export('EnemyJackal')
    for front in (True,False):
        knee = -.084 if front else .09
        spine(plate,(0,0,0,.129),(knee,0,-.24,.103),(-.079,0,-.44,.062),(.014,0,-.557,.069))
        band(gold,(-.059,0,-.416),.077,.021)
        ball(ink,(.066,0,-.551),(.152,.098,.072))
        for y in (-.047,.047):
            spine(ivory,(.144,y,-.55,.036),(.23,y,-.602,.003))
        export('Jackal_LegFront' if front else 'Jackal_LegRear')


def causeway():
    # 4 m square ancient pier. Flush top and chamfered corners for clean jumps.
    for z,size,h,mat in [(.47,3.72,.94,'BossStone'),(.85,3.81,.05,'BossRuneFloor'),
                         (.927,3.92,.104,'RuinTrimGold'),(.98,4,.06,'RuinStone')]:
        parts.append(art.add_part('cube',(0,0,z),scale=(size,size,h),mat=material(mat),
                                  bevel=min(.048,h*.25), smooth=False))
    for s in sides:
        for axis in (0,1):
            parts.append(art.build_hex_slab(.27,.31,.063,mat=material('RuinTrimGold'),
                         location=(s*1.866*(1-axis),s*1.866*axis,.46),rotation=(0,0,axis*pi/2)))
    export('SanctumPier')


if __name__ == '__main__':
    art.clear_scene()
    eclipse()
    caldera()
    wilds()
    causeway()
