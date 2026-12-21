#!/usr/bin/env python3
"""Render the HUD's 5x5 original skill atlas using Pillow and librsvg or CairoSVG.

Rows follow the character registry. Columns are primary, secondary, movement,
special and fifth skill. All shapes use a shared 100-unit drawing space.
"""
from pathlib import Path
from io import BytesIO
from PIL import Image

try:
    import gi
    gi.require_version("Rsvg", "2.0")
    from gi.repository import Rsvg
except (ImportError, ValueError):
    import cairosvg
    Rsvg = None

ROOT = Path(__file__).resolve().parents[2]
CELL = 256
# Shadow, body, rim, high light, contrast.
PALETTES = [
    ("8c2613", "ff661e", "ffd451", "fffcca", "6bfaff"),
    ("114a86", "09aedf", "89faff", "f2ffff", "ffbd3e"),
    ("a51d43", "ff4826", "ffae25", "fffbd2", "66eaff"),
    ("501181", "ae40f5", "ff86ef", "fff7fe", "96f9ff"),
    ("06684e", "0bc974", "c4fa48", "ffffd4", "ff89de"),
]


def path(d, color="paint", width=0, stroke="ink"):
    return f'<path d="M{d}" fill="{color}" stroke="{stroke}" stroke-width="{width}" stroke-linejoin="round" stroke-linecap="round"/>'


def disk(x, y, r, color="paint", w=0, stroke="ink"):
    return f'<circle cx="{x}" cy="{y}" r="{r}" fill="{color}" stroke="{stroke}" stroke-width="{w}"/>'


def spin(art, deg, x=50, y=50):
    return f'<g transform="rotate({deg} {x} {y})">{art}</g>'


def flare(x, y, r, color="light"):
    return f'<g transform="translate({x} {y}) scale({r/10})">' + path(
        "0 -12 Q1 -1 10 0 Q1 1 0 12 Q-1 1 -10 0 Q-1 -1 0 -12", color) + "</g>"


def repeat(art, n):
    return "".join(spin(art, i*360/n) for i in range(n))


def ironbeak():
    # Segmented, foreshortened rocket gauntlet
    fist = path("2 90 L26 48 43 62 34 97 26 81Z", "body")
    fist += path("6 96 L35 55 41 67Z", "light")
    fist += path("14 49 L37 19 77 28 85 47 52 80 21 69Z", "shadow", 4)
    for i in range(4):
        fist += f'<g transform="translate({35+14*i} {18-4*i})">' + path(
            "0 0 L8 -2 15 13 10 22 0 23 -6 7Z", "paint", 3) + path("-4 6 L1 1 7 0 10 6Z", "light") + "</g>"
    fist += path("20 50 L24 27 44 28 55 43 47 51 37 44 38 58Z", "metal", 3)
    fist += path("18 47 L52 70 42 83 9 58Z", "metal", 3) + path("23 57 L39 68 32 73Z","accent")
    yield fist + path("47 58 L69 43 51 64Z M12 47 L2 34 18 41Z M19 30 L12 12 26 23Z","rim") + flare(85,39,11)
    # Cable and barbed hook
    yield (path("6 96 Q42 95 39 60", "none", 9, "accent")
           + path("35 72 L24 53 44 25 51 35 Q80 0 93 9 L78 42 72 30 Q55 45 54 62Z", "metal", 3)
           + path("31 60 Q9 52 8 18 L27 35 38 30 38 54Z","paint", 3)
           + disk(39,60,13,"rim",3)+disk(39,60,6,"ink")+flare(88,11,8))
    # Supersonic piston
    yield (path("3 74 L40 34 34 53 61 69 17 94 35 73Z", "body")
           + path("2 96 L44 50 53 63Z", "light")
           + path("27 38 L43 22 82 57 64 76 38 64Z", "paint", 4)
           + path("44 26 L59 13 86 39 75 53Z M21 51 L30 42 60 73 48 82Z", "metal", 3)
           + path("60 23 L95 5 77 40Z", "accent", 2)
           + path("37 42 L51 45 57 59 44 54Z","light")+flare(91,9,8))
    # Tesla relay
    yield (path("7 75 L31 59 69 59 93 75 50 93Z", "paint", 4)
           + path("29 22 L50 9 71 22 59 67 50 78 41 67Z","metal",3)
           + path("30 22 L50 34 70 22 50 11Z","accent")
           + path("21 8 L3 43 14 40 10 64 32 30 19 33Z M81 14 L68 43 79 40 74 62 97 29 85 32Z","accent")
           + path("37 43 L50 48 63 43 M39 56 L50 61 61 56","none",5))
    yield (path("50 4 L87 18 Q88 69 50 94 Q12 69 13 18Z","metal",3)
           + path("50 16 L76 26 Q74 60 50 80 Q26 60 24 26Z","shadow")
           + path("50 16 L76 26 Q74 60 50 80Z","body")
           + flare(50,44,23)+path("3 32 Q0 60 23 79 M97 32 Q100 60 77 79","none",4,"accent"))


def ricochet():
    pellet = path("41 85 L40 32 Q50 3 60 32 L59 53 50 78Z","paint",3)+path("45 39 L50 23 54 37Z","light")
    yield (spin(pellet,-46,50,84)+spin(pellet,46,50,84)
           + path("48 91 L37 27 Q38 12 50 4 Q62 12 63 27Z","metal",3)
           + path("37 31 L63 31 61 42 39 42Z","accent",2)+flare(50,82,14))
    blade = path("34 48 Q17 24 65 3 L53 19 78 15 Q60 22 60 39Z","metal",3)
    yield repeat(path("7 37 Q17 7 45 4 Q25 12 7 37","rim")+blade,3)+disk(50,50,21,"ink")+disk(50,50,13,"accent")+disk(50,50,6,"ink")
    # Burning fuse and rolling smoke
    smoke = path("44 48 Q69 42 64 26 Q57 10 86 14","none",6,"accent")
    for x,y,r in [(19,64,13),(29,41,16),(45,30,17),(76,58,18),(70,75,15)]:
        smoke += disk(x,y,r,"paint",2)
    smoke += spin(path("40 46 L40 32 60 32 60 46Z","metal",3)+disk(50,65,27,"ink",4,"light")
                  +path("28 67 Q31 42 56 44 Q39 48 28 67","rim"),24,50,65)
    yield smoke+flare(86,14,11,"accent")+flare(47,61,10)
    yield (disk(50,50,32,"none",7,"rim")+repeat(path("46 3 L54 3 50 36Z","light"),4)
           + path("4 96 L42 42 96 4 57 57Z","accent",3)+disk(50,50,9,"light"))
    slug = (path("40 43 L40 15 Q50 -4 60 15 L60 43Z","metal",3)+path("40 28 L60 28","none",4)
            +path("41 44 L59 44 50 104Z","rim",3)+path("47 49 L53 49 50 95Z","light"))
    yield spin(slug,-45)+spin(slug,45)+flare(50,50,20,"accent")


def solaris():
    yield (path("6 70 L18 37 59 8 41 39Z M25 93 L59 57 93 48 58 81Z","accent",3)
           +path("7 91 Q29 54 41 25 L43 42 Q56 17 92 8 Q95 52 46 65 L60 53Z","paint",3)
           +flare(68,34,16)+flare(27,32,10)+flare(67,70,10))
    yield (repeat(path("17 59 Q1 1 77 9 Q20 16 39 49Z","paint"),3)
           +disk(50,50,27,"ink",5,"light")+spin(path("2 50 Q49 67 98 50 Q49 80 2 50","rim"),-27))
    yield (path("50 2 L92 67 61 49 69 93 50 72 31 93 39 49 8 67Z","paint",3)
           +path("50 25 L71 61 50 50 29 61Z","light")
           +path("10 42 L16 16 23 31Z M90 42 L84 16 77 31Z M43 80 L50 97 57 80Z","accent"))
    yield (path("6 87 Q46 75 94 87 Q50 106 6 87","body")
           +path("18 45 L28 10 31 34Z M76 71 L91 33 92 60Z","rim")
           +spin(path("29 52 L41 20 44 35 53 -3 63 40 71 24 73 53 Q52 100 29 52","paint",3)
                 +disk(51,56,17,"light")+flare(51,56,17,"body"),24)+flare(37,83,14))
    pair = path("14 64 C-14 3 101 13 73 48 C74 22 9 21 14 64Z","rim")
    yield spin(pair+spin(pair,180)+flare(26,55,24)+flare(73,45,24,"accent"),-30)


def vex():
    yield (path("6 91 L56 28 66 35 16 96Z","metal",3)
           +path("13 37 Q85 -31 92 82 Q69 24 30 46 L37 31Z","paint",3)
           +path("26 35 Q82 3 92 82 Q67 19 26 35","light")+flare(56,30,12,"accent"))
    blade = path("40 48 Q27 29 6 38 Q19 17 48 20 L37 29 60 32Z","metal",3)
    yield repeat(blade,5)+disk(50,50,19,"ink")+flare(50,50,16)
    yield (path("1 64 L50 7 29 52Z M34 93 L80 34 63 74Z","body")
           +path("5 84 L51 33 52 43 97 9 62 62 60 54Z","metal",3)
           +path("21 75 L86 22 57 54Z","accent")+flare(66,39,15))
    yield (path("6 5 Q58 40 88 94 Q41 46 6 5","accent")
           + path("5 42 L56 3 31 30Z M95 58 L44 97 69 70Z M38 6 L97 64 49 30Z M4 51 L55 95 38 74Z","body")
           +repeat(path("11 89 Q58 7 93 14 Q52 32 11 89","metal",2),2)
           +spin(path("4 86 L84 6 55 50Z","rim"),85)+flare(52,48,22))
    yield (path("12 34 Q11 9 50 10 Q89 9 88 34 L82 64 67 70 63 87 37 87 33 70 18 64Z","metal",4)
           +path("22 36 L46 50 Q25 72 22 36 M78 36 L54 50 Q75 72 78 36 M50 55 L57 68 43 68Z M42 77 L45 88 M58 77 L55 88","ink",3)
           +flare(50,24,17,"body"))


def bramble():
    seed = (path("50 90 Q50 60 36 43 Q27 8 50 12 Q72 8 65 43 Q49 65 50 90","paint",3)
            +disk(46,27,6,"light"))
    yield spin(seed,-39,50,80)+spin(seed,39,50,80)+seed+disk(86,61,6,"accent")+disk(15,70,4,"rim")
    yield (path("4 82 Q39 62 96 81 Q70 105 4 82","body")
           +spin(path("34 8 L64 8 61 19 59 19 59 34 Q98 70 60 79 L38 79 Q3 70 41 34 L41 19 34 19Z","metal",3)
                 +path("27 53 L71 47 Q82 74 46 74 Q24 72 27 53","shadow")
                 +path("49 44 L49 67 M37 56 L61 56","none",7,"rim"),30)+disk(82,28,7,"accent"))
    paw = path("25 62 Q49 20 75 62 Q91 88 51 75 Q5 91 25 62","metal",3)
    for x,y in [(17,45),(37,27),(62,27),(83,45)]:
        paw += f'<g transform="translate({x-50} {y-25})">' + path("50 6 Q69 35 50 37 Q31 35 50 6","paint",2) + "</g>"
    yield paw+path("5 68 L37 84 27 82 49 96 73 82 63 84 95 68 81 88 49 97 18 87Z","rim")
    petal=path("50 56 Q18 32 50 4 Q82 32 50 56","paint",3)
    yield repeat(petal + path("50 10 L55 22 50 29 45 22Z","light"),5)+disk(50,50,21,"shadow",3)+path("50 38 L50 62 M38 50 L62 50","none",8,"light")
    vine=path("17 77 Q3 52 12 26 L24 41 43 25 39 52 24 52 Q25 74 46 80 L50 62 65 81 Q33 101 17 77","metal",3)
    yield vine+spin(vine,180)+flare(50,50,13,"accent")


def render(art, palette):
    shadow, body, rim, light, accent = palette
    for token, color in zip(("shadow","body","rim","light","accent","ink"),(*palette,"100c24")):
        art = art.replace(f'"{token}"', f'"#{color}"')
    art = art.replace('"metal"', '"url(#metal)"').replace('"paint"', '"url(#paint)"')
    svg = f"""<svg xmlns="http://www.w3.org/2000/svg" width="768" height="768" viewBox="-6 -6 112 112">
    <defs>
    <linearGradient id="paint" x2=".3" y2="1"><stop stop-color="#{light}"/>
    <stop offset=".26" stop-color="#{rim}"/><stop offset=".68" stop-color="#{body}"/>
    <stop offset="1" stop-color="#{shadow}"/></linearGradient>
    <linearGradient id="metal" x2=".65" y2=".82"><stop stop-color="#{rim}"/>
    <stop offset=".47" stop-color="#{light}"/><stop offset=".48" stop-color="#{rim}"/>
    <stop offset="1" stop-color="#{body}"/></linearGradient></defs>{art}</svg>""".encode()
    if Rsvg:
        pixels = Rsvg.Handle.new_from_data(svg).get_pixbuf()
        img = Image.frombytes("RGBA", (768,768), pixels.get_pixels())
    else:
        img = Image.open(BytesIO(cairosvg.svg2png(bytestring=svg))).convert("RGBA")
    return img.resize((CELL,CELL),Image.Resampling.LANCZOS)


def main():
    atlas = Image.new("RGBA",(CELL*5,CELL*5))
    for row, hero in enumerate((ironbeak,ricochet,solaris,vex,bramble)):
        skills = list(hero())
        assert len(skills) == 5
        for col, art in enumerate(skills):
            cell = render(art,PALETTES[row])
            x,y,r,b = cell.getbbox()
            assert min(x,y,CELL-r,CELL-b)>0,(hero.__name__,col)
            atlas.paste(cell,(CELL*col,CELL*row))
    target = ROOT / "AssetsStaging/Textures/Icons/T_AbilityEmblems.png"
    target.parent.mkdir(parents=True,exist_ok=True)
    atlas.save(target)


if __name__ == "__main__":
    main()
