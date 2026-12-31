"""Builds DuckCarved-Bold.ttf, the lettering of names and headings.

It is Open Sans Bold (Apache License 2.0) with every curve cut into a few straight facets, like the
low-poly ducks, and slightly heavier strokes. No extra packages needed.

    python Tools/fonts/build_duck_carved.py [--weight 36] [out.ttf]
"""
import math
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "AssetsStaging/Fonts/OpenSans-Bold.ttf"
TARGET = ROOT / "AssetsStaging/Fonts/DuckCarved-Bold.ttf"
FAMILY, STYLE = "Duck Carved", "Bold"


def read_tables(data):
    tables = {}
    for i in range(struct.unpack(">H", data[4:6])[0]):
        tag, _, offset, length = struct.unpack(">4sIII", data[12 + 16 * i:28 + 16 * i])
        tables[tag.decode()] = data[offset:offset + length]
    return tables


def read_contours(glyph):
    """[(x, y, on curve)] per contour of a simple glyph"""
    count = struct.unpack(">h", glyph[:2])[0]
    ends = struct.unpack(f">{count}H", glyph[10:10 + 2 * count])
    at = 10 + 2 * count
    at += 2 + struct.unpack(">H", glyph[at:at + 2])[0]
    total, flags = ends[-1] + 1, []
    while len(flags) < total:
        flag = glyph[at]
        at += 1
        flags.append(flag)
        if flag & 8:
            flags += [flag] * glyph[at]
            at += 1

    def axis(short, same):
        nonlocal at
        value, out = 0, []
        for flag in flags:
            if flag & short:
                value += glyph[at] if flag & same else -glyph[at]
                at += 1
            elif not flag & same:
                value += struct.unpack(">h", glyph[at:at + 2])[0]
                at += 2
            out.append(value)
        return out

    xs, ys = axis(2, 16), axis(4, 32)
    contours, start = [], 0
    for end in ends:
        contours.append([(xs[i], ys[i], flags[i] & 1) for i in range(start, end + 1)])
        start = end + 1
    return contours


def facet(contour):
    """Keeps the corners and the curves' control points: a curve becomes the polygon around it."""
    out = []
    for i, (x, y, on) in enumerate(contour):
        before, after = contour[i - 1], contour[(i + 1) % len(contour)]
        if on and not before[2] and not after[2]:
            # The smooth middle of a curve lies on the line between its control points
            a = math.atan2(y - before[1], x - before[0])
            b = math.atan2(after[1] - y, after[0] - x)
            if abs(math.remainder(b - a, math.tau)) < .2:
                continue
        if not on:
            # A curve with a single control point would leave a square corner: saw it off
            a, b = [(o[0], o[1]) if o[2] else ((o[0] + x) / 2, (o[1] + y) / 2) for o in (before, after)]
            turn = math.remainder(math.atan2(b[1] - y, b[0] - x) - math.atan2(y - a[1], x - a[0]), math.tau)
            if abs(turn) > 1.1:
                out += [(x + (o[0] - x) * .5, y + (o[1] - y) * .5) for o in (a, b)]
                continue
        out.append((x, y))
    # Close neighbours make crumbs instead of facets
    kept = []
    for point in out:
        if not kept or math.dist(point, kept[-1]) > 26:
            kept.append(point)
    while len(kept) > 3 and math.dist(kept[0], kept[-1]) <= 26:
        kept.pop()
    return kept if len(kept) > 2 else out


def thicken(points, by):
    """Moves every edge outward. Holes run the other way round, so they shrink."""
    out = []
    for i, (x, y) in enumerate(points):
        px, py = points[i - 1]
        nx, ny = points[(i + 1) % len(points)]
        a, b = math.hypot(x - px, y - py) or 1, math.hypot(nx - x, ny - y) or 1
        n1, n2 = (-(y - py) / a, (x - px) / a), (-(ny - y) / b, (nx - x) / b)
        reach = max(.45, 1 + n1[0] * n2[0] + n1[1] * n2[1])
        out.append((round(x + (n1[0] + n2[0]) * by / reach), round(y + (n1[1] + n2[1]) * by / reach)))
    return out


def write_simple(contours):
    points = [p for c in contours for p in c]
    xs, ys = [p[0] for p in points], [p[1] for p in points]
    out = struct.pack(">hhhhh", len(contours), min(xs), min(ys), max(xs), max(ys))
    end = -1
    for contour in contours:
        end += len(contour)
        out += struct.pack(">H", end)
    out += struct.pack(">H", 0) + b"\x01" * len(points)
    for values in (xs, ys):
        last = 0
        for value in values:
            out += struct.pack(">h", value - last)
            last = value
    return out


def strip_composite(glyph):
    out, at = bytearray(glyph[:10]), 10
    while True:
        flags = struct.unpack(">H", glyph[at:at + 2])[0]
        size = 4 + (4 if flags & 1 else 2) + (2 if flags & 8 else 4 if flags & 64 else 8 if flags & 128 else 0)
        out += struct.pack(">H", flags & ~0x100) + glyph[at + 2:at + size]
        at += size
        if not flags & 32:
            return bytes(out)


def build_names():
    lines = {0: "Based on Open Sans, digitized data copyright 2010-2011 Google Corporation. Outlines changed for Duck.",
             1: FAMILY, 2: STYLE, 3: f"{FAMILY} {STYLE} 1.0", 4: f"{FAMILY} {STYLE}", 5: "Version 1.0",
             6: "DuckCarved-Bold", 13: "Licensed under the Apache License, Version 2.0",
             14: "http://www.apache.org/licenses/LICENSE-2.0"}
    records, text = b"", b""
    for key, line in lines.items():
        raw = line.encode("utf-16-be")
        records += struct.pack(">HHHHHH", 3, 1, 0x409, key, len(raw), len(text))
        text += raw
    return struct.pack(">HHH", 0, len(lines), 6 + len(records)) + records + text


def checksum(data):
    data += b"\0" * (-len(data) % 4)
    return sum(struct.unpack(f">{len(data) // 4}I", data)) & 0xFFFFFFFF


def main():
    args = sys.argv[1:]
    weight = 36
    if "--weight" in args:
        at = args.index("--weight")
        weight = int(args[at + 1])
        del args[at:at + 2]
    target = Path(args[0]) if args else TARGET
    tables = read_tables(SOURCE.read_bytes())
    count = struct.unpack(">H", tables["maxp"][4:6])[0]
    long_loca = struct.unpack(">h", tables["head"][50:52])[0]
    loca = struct.unpack(f">{count + 1}{'I' if long_loca else 'H'}", tables["loca"][:(count + 1) * (4 if long_loca else 2)])
    if not long_loca:
        loca = [2 * v for v in loca]
    glyf, offsets = b"", [0]
    for i in range(count):
        glyph = tables["glyf"][loca[i]:loca[i + 1]]
        if glyph:
            if struct.unpack(">h", glyph[:2])[0] >= 0:
                glyph = write_simple([thicken(facet(c), weight) for c in read_contours(glyph)])
            else:
                glyph = strip_composite(glyph)
            glyph += b"\0" * (-len(glyph) % 4)
        glyf += glyph
        offsets.append(len(glyf))
    metrics = struct.unpack(">H", tables["hhea"][34:36])[0]
    hmtx = bytearray(tables["hmtx"])
    for i in range(metrics):
        advance = struct.unpack(">H", hmtx[4 * i:4 * i + 2])[0]
        if advance:
            hmtx[4 * i:4 * i + 2] = struct.pack(">H", advance + weight)
    head = bytearray(tables["head"])
    head[8:12] = b"\0\0\0\0"
    head[50:52] = struct.pack(">h", 1)
    new = {"OS/2": tables["OS/2"], "cmap": tables["cmap"], "glyf": glyf, "head": bytes(head), "hhea": tables["hhea"],
           "hmtx": bytes(hmtx), "kern": tables["kern"], "loca": struct.pack(f">{count + 1}I", *offsets),
           "maxp": tables["maxp"], "name": build_names(), "post": tables["post"]}
    order = max(1 << i for i in range(5) if 1 << i <= len(new))
    out = struct.pack(">IHHHH", 0x00010000, len(new), order * 16, int(math.log2(order)), len(new) * 16 - order * 16)
    at, body, head_at = 12 + 16 * len(new), b"", 0
    for tag, data in sorted(new.items()):
        if tag == "head":
            head_at = at + len(body)
        out += struct.pack(">4sIII", tag.encode(), checksum(data), at + len(body), len(data))
        body += data + b"\0" * (-len(data) % 4)
    font = bytearray(out + body)
    font[head_at + 8:head_at + 12] = struct.pack(">I", (0xB1B0AFBA - checksum(bytes(font))) & 0xFFFFFFFF)
    target.write_bytes(font)
    print(f"{target.name}: {count} glyphs, {len(font) // 1024} KB")


if __name__ == "__main__":
    main()
