"""Shared base for champion skins. A skin re-runs its hero's builder, repaints it, drops parts by name and adds new ones.

Build and photograph one hero file (about 10-20 s a skin):
    blender --background --factory-startup --python-exit-code 1 --python Tools/blender/skins/<hero>.py -- [SkinId ...] [--final]

Without --final only Saved/Skins/<SkinId>.png is drawn (front, rear, and face). With --final the portrait is written too.
Outputs: AssetsStaging/Meshes/SM_DuckSkin_<SkinId>.glb, AssetsStaging/Meshes/Skins/<SkinId>.json (palette),
AssetsStaging/Textures/UI/T_UI_Skin_<SkinId>.png.
"""
import json
import sys
from math import radians
from pathlib import Path

import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "Tools/blender"))
import build_hero_bodies as b  # noqa: E402
import build_hero_weapons_and_portraits as studio  # noqa: E402

MESHES = ROOT / "AssetsStaging/Meshes"
PALETTES = MESHES / "Skins"
UI = ROOT / "AssetsStaging/Textures/UI"
QA = ROOT / "Saved/Skins"
MAX_TRIS = 4200
BUILDERS = {"Aegis": b.build_aegis, "Strider": b.build_strider, "PyreSeer": b.build_pyreseer,
            "UmbraBlade": b.build_umbrablade, "VerdantWarden": b.build_verdantwarden}
_make_mat, _export = b.make_mat, b._export_hero


def build(skin_id, paint, drop=(), add=None, move=None, weapon=None):
    """paint: {"AegisPlate": (hex, metal, rough, glow)} replaces the hero's own colours, by slot name without M_.
    drop: part-name prefixes to delete. add(m): builds new parts; m("AegisPlate") or m("AegisIce", hex, metal, rough, glow)
    returns a material. weapon: {"WepGold": (hex, metal, rough, glow)} repaints slots of any held weapon (names in
    WEAPON_MAT_SPECS). New slot names must start with the hero id. move(obj): optional tweak of each kept part.
    """
    hero = skin_id.split("_")[0]

    def painted(name, hex_rgb, metal=0.0, rough=0.54, glow=0.0):
        key = name.removeprefix("M_")
        if key in paint:
            hex_rgb, metal, rough, glow = paint[key]
        return _make_mat(name, hex_rgb, metal=metal, rough=rough, glow=glow)

    def mat(name, *spec):
        if spec:
            return _make_mat(name, spec[0], *spec[1:])
        found = bpy.data.materials.get("M_" + name)
        if not found:
            raise KeyError(name)
        return found

    result = {}

    def export(hero_name, required_extra=None):
        dropped = set()
        for part in list(b.PARTS):
            hit = next((d for d in drop if part.name.startswith(d)), None)
            if hit:
                dropped.add(hit)
                b.PARTS.remove(part)
                bpy.data.objects.remove(part, do_unlink=True)
            elif move:
                move(part)
        if set(drop) - dropped:
            raise RuntimeError(f"{skin_id}: no part starts with {set(drop) - dropped}")
        if add:
            add(mat)
        for name, spec in (weapon or {}).items():
            if "M_" + name not in studio.WEAPON_MAT_SPECS:
                raise KeyError(name)
            _make_mat(name, spec[0], *spec[1:])
        result.update(_finish(skin_id, hero_name))

    b.PALETTE.clear()
    b.make_mat, b._export_hero = painted, export
    try:
        BUILDERS[hero]()
    finally:
        b.make_mat, b._export_hero = _make_mat, _export
    return result


def _finish(skin_id, hero):
    bpy.ops.object.select_all(action="DESELECT")
    for part in b.PARTS:
        part.select_set(True)
    bpy.context.view_layer.objects.active = b.PARTS[0]
    bpy.ops.object.join()
    obj = bpy.context.active_object
    obj.name = f"SM_DuckSkin_{skin_id}"
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=radians(66.0), island_margin=0.015)
    bpy.ops.object.mode_set(mode="OBJECT")

    used = {p.material_index for p in obj.data.polygons}
    mats = [m.name for i, m in enumerate(obj.data.materials) if i in used]
    # The game paints the shared feet and wings from these slots, so every skin must keep all of them in use.
    need = [f"M_{hero}{s}" for s in ("Plate", "Trim", "Down")] + ["M_PortraitBill", "M_PortraitLeather"]
    lost = [m for m in need if m not in mats]
    if lost:
        raise RuntimeError(f"{skin_id} lost slots {lost}")
    tris = sum(len(p.vertices) - 2 for p in obj.data.polygons)
    lo = [min(v.co[i] for v in obj.data.vertices) for i in range(3)]
    hi = [max(v.co[i] for v in obj.data.vertices) for i in range(3)]
    if not 900 <= tris <= MAX_TRIS:
        raise RuntimeError(f"{skin_id}: {tris} tris, limit {MAX_TRIS}")
    if not (0.02 <= lo[2] <= 0.36 and 1.3 <= hi[2] <= 2.1 and hi[0] - lo[0] < 1.56 and hi[1] - lo[1] < 1.76):
        raise RuntimeError(f"{skin_id}: bounds {lo} {hi}")
    path = MESHES / f"SM_DuckSkin_{skin_id}.glb"
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.ops.export_scene.gltf(filepath=str(path), export_format="GLB", use_selection=True, export_apply=True,
                              export_yup=True, export_normals=True)
    PALETTES.mkdir(parents=True, exist_ok=True)
    (PALETTES / f"{skin_id}.json").write_text(json.dumps({m: v for m, v in b.PALETTE.items() if m in mats or m.startswith("M_Wep")}, indent=2) + "\n")
    print(f"[SKIN] {skin_id} {tris} tris, z {lo[2]:.2f}..{hi[2]:.2f}, "
          f"size {hi[0]-lo[0]:.2f} x {hi[1]-lo[1]:.2f}, slots {mats}")
    return {"tris": tris}


def _stage(skin_id, loc, yaw, palette, armed=True):
    """Body, painted limbs and the champion's weapon, mounted as the game does."""
    hero = skin_id.split("_")[0]
    root = bpy.data.objects.new("Stage", None)
    bpy.context.collection.objects.link(root)
    root.location, root.rotation_euler = loc, (0, 0, radians(yaw))
    studio._import_glb(MESHES / f"SM_DuckSkin_{skin_id}.glb", palette=palette, parent=root)
    for limb, at in (("FootL", (-0.02, 0.15, 0.26)), ("FootR", (-0.02, -0.15, 0.26)),
                     ("WingL", (-0.04, 0.32, 0.56)), ("WingR", (-0.04, -0.32, 0.56))):
        _, objs = studio._import_glb(MESHES / f"SM_DuckHero_{limb}.glb", loc=at, parent=root)
        studio._recolor_limb_from_hero(objs, hero, palette)
    if not armed:
        return
    _, weapon, off, rot, scale = next(w for w in studio.HERO_WEAPON_LOADOUT if w[0] == hero)
    studio._import_glb(MESHES / f"{weapon}.glb", loc=off, rot=rot, scale=scale, parent=root,
                       palette={**json.loads((MESHES / "weapon_palette.json").read_text()), **palette})


def sheet(skin_id):
    """Front three-quarter, gameplay rear view, and a close look at the head."""
    b.clear_scene()
    palette = json.loads((PALETTES / f"{skin_id}.json").read_text())
    studio._setup_cycles(1500, 640, samples=12, bg_rgb=(0.10, 0.12, 0.17))
    _stage(skin_id, (-1.75, 0, 0), -62, palette)
    _stage(skin_id, (0.15, 0, 0), 118, palette)
    _stage(skin_id, (1.42, -2.6, -0.02), -62, palette, armed=False)
    studio._add_area_light("Key", (-3, -5, 4.5), (0, 0, .9), 700, 3, (1, .96, .9))
    studio._add_area_light("Fill", (4, -5, 1.5), (0, 0, .8), 350, 3.5, (.8, .9, 1))
    studio._add_area_light("Rim", (0, 3, 4), (0, 0, .9), 600, 4, (.85, .94, 1))
    cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam"))
    bpy.context.collection.objects.link(cam)
    studio._point_camera(cam, (0, -8.6, 1.25), (0, 0, .93), 58)
    bpy.context.scene.camera = cam
    QA.mkdir(parents=True, exist_ok=True)
    bpy.context.scene.render.filepath = str(QA / f"{skin_id}.png")
    bpy.ops.render.render(write_still=True)


def portrait(skin_id):
    """Same studio as the champion portraits, so the cards match."""
    hero = skin_id.split("_")[0]
    palette = json.loads((PALETTES / f"{skin_id}.json").read_text())
    specs, load = studio.PORTRAIT_SPECS, studio._import_glb
    accent = next((v["color"] for k, v in palette.items() if v["emissive"] > 0), (0.3, 0.6, 0.9))
    spec = dict(specs[hero])
    spec["bg_glow"] = tuple(0.03 + 0.30 * c for c in accent)
    spec["bg_dark"] = tuple(0.012 + 0.03 * c for c in accent)
    spec["rim_color"] = tuple(0.35 + 0.65 * c for c in accent)

    def body(path, **kw):
        kw["palette"] = palette
        return load(MESHES / f"SM_DuckSkin_{skin_id}.glb", **kw)

    out = UI / f"T_UI_Portrait_{hero}.png"
    keep = out.read_bytes() if out.exists() else None
    studio.PORTRAIT_SPECS, studio._import_glb = {hero: spec}, body
    try:
        studio.render_portraits()
        out.replace(UI / f"T_UI_Skin_{skin_id}.png")
    finally:
        studio.PORTRAIT_SPECS, studio._import_glb = specs, load
        if keep:
            out.write_bytes(keep)


def main(skins):
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    wanted = [a for a in args if not a.startswith("--")] or list(skins)
    for skin_id in wanted:
        skins[skin_id]()
        sheet(skin_id)
        if "--final" in args:
            portrait(skin_id)
