"""Read-only pre-export checks for a Blender scene bound for Unreal. Changes nothing.

Inside Blender (Blender MCP execute_blender_code): paste the file, set COLLECTION, read `result`.
Headless: blender -b file.blend --python validate_blender.py --python-exit-code 1 -- [Collection]
          prints "VALIDATION {json}" and exits 1 on errors.

Levels: error = will break the import or the asset; warning = often wrong, check it;
recommendation = convention from references/*.md. Unapplied rotation, non-manifold edges on
render meshes and an object away from the origin are warnings, not errors: they can be intended.
Rules and reasons: references/meshes.md, rigging-animation.md, collision-physics.md."""
import bpy, bmesh, os, re, sys

COLLECTION = None          # name of the asset collection, or None for all visible objects

COLL = re.compile(r'^(UCX|UBX|UCP|USP)_(?P<base>.+?)(_\d+)?$')
SUFFIX = re.compile(r'\.\d{3}$')
BAD_BONE = re.compile(r'(\.\d{3}$|\.[LR]$|\s)')

def validate(collection=None):
    out = {"error": [], "warning": [], "recommendation": []}
    add = lambda lvl, obj, msg: out[lvl].append(f"{obj}: {msg}")
    sc = bpy.context.scene
    us = sc.unit_settings
    if us.system != 'METRIC' or abs(us.scale_length - 0.01) > 1e-6:
        add("error", "scene", f"unit system {us.system}, Unit Scale {us.scale_length:g}; expected METRIC, 0.01 "
            "(1 BU = 1 cm). At 1.0 the FBX carries a factor 100 (coordinates-units.md)")
    if us.length_unit != 'CENTIMETERS':
        add("recommendation", "scene", f"Length {us.length_unit}; Centimeters makes Dimensions read in Unreal units")
    if collection:
        if collection not in bpy.data.collections:
            add("error", "scene", f"collection '{collection}' not found"); return out
        objs = list(bpy.data.collections[collection].all_objects)
    else:
        objs = [o for o in sc.objects if o.visible_get()]
    if not objs:
        add("error", "scene", "no objects to export"); return out
    hidden = [o.name for o in objs if not o.visible_get()]
    if hidden:
        add("warning", "scene", f"hidden objects are skipped by selection export: {hidden}")
    names = {o.name for o in objs}

    for o in objs:
        s, r = o.scale, o.rotation_euler
        if o.type in {'MESH', 'ARMATURE'}:
            if any(v < 0 for v in s):
                add("error", o.name, f"negative scale {tuple(round(v, 4) for v in s)}: flips winding; build both sides as real geometry")
            elif any(abs(v - 1) > 1e-4 for v in s):
                lvl = "error" if o.type == 'ARMATURE' else "warning"
                add(lvl, o.name, f"scale {tuple(round(v, 4) for v in s)} not applied"
                    + (" (non-uniform)" if max(s) - min(s) > 1e-4 else ""))
            if o.rotation_mode != 'QUATERNION' and any(abs(v) > 1e-4 for v in r):
                add("warning", o.name, "rotation not applied; static meshes bake it into vertices, rigs need it applied before animating")
            if o.parent is None and o.location.length > 1e-4 and not COLL.match(o.name):
                add("warning", o.name, f"not at world origin {tuple(round(v, 3) for v in o.location)}; the Unreal pivot is the world origin")

        if o.type == 'ARMATURE':
            arm = o.data
            bones = [b.name for b in arm.bones]
            roots = [b.name for b in arm.bones if b.parent is None]
            if o.name in bones:
                add("error", o.name, f"bone named like the armature object: Unreal makes '{o.name}1'")
            if o.name != "Armature":
                add("recommendation", o.name, "object becomes the root bone in Unreal (only 'Armature' is dropped); "
                    "intended only for Layout B (object 'root', no bone 'root')")
            elif "root" not in roots:
                add("warning", o.name, f"Layout A expects first bone 'root'; roots are {roots}")
            if len(roots) > 1:
                add("error", o.name, f"{len(roots)} root bones {roots}; Unreal needs one hierarchy root")
            bad = [b for b in bones if BAD_BONE.search(b)]
            if bad:
                add("warning", o.name, f"bone names with .L/.R/.001/spaces: {bad[:10]}")
            if not any(b.use_deform for b in arm.bones):
                add("error", o.name, "no deform bones (use_armature_deform_only would export none)")
            continue

        if o.type != 'MESH':
            continue
        me = o.data
        g = COLL.match(o.name)
        bm = bmesh.new(); bm.from_mesh(me)
        try:
            nonman = sum(1 for e in bm.edges if not e.is_manifold)
            degen = sum(1 for f in bm.faces if f.calc_area() < 1e-8)
            loose = sum(1 for v in bm.verts if not v.link_edges)
            ngons = sum(1 for f in bm.faces if len(f.verts) > 4)
        finally:
            bm.free()
        if g:
            if g.group('base') not in names:
                add("error", o.name, f"no render mesh '{g.group('base')}' in the export: collision would import as geometry or be dropped")
            if g.group(1) == 'UBX':
                add("warning", o.name, "MCP StaticMeshTools.import_file drops UBX_; use UCX_ or the editor dialog")
            if nonman:
                add("error", o.name, f"{nonman} non-manifold edges: collision hulls must be closed")
            if len(o.material_slots):
                add("recommendation", o.name, "collision mesh has material slots; none are needed")
            continue
        if not me.uv_layers:
            add("error", o.name, "no UV map (textures fail, tangents warn on import)")
        elif len(me.uv_layers) > 1:
            add("recommendation", o.name, f"{len(me.uv_layers)} UV maps; UV0 for materials, a second only for baked lightmaps")
        if not o.material_slots:
            add("warning", o.name, "no material slots; Unreal assigns WorldGridMaterial")
        for i, sl in enumerate(o.material_slots):
            if sl.material is None:
                add("error", o.name, f"empty material slot {i}")
                continue
            if SUFFIX.search(sl.material.name):
                add("warning", o.name, f"material '{sl.material.name}' has a .00N suffix; slot names drive reimport matching")
            if sl.material.use_nodes and sl.material.node_tree:
                for n in sl.material.node_tree.nodes:
                    if n.type == 'TEX_IMAGE' and n.image and n.image.source == 'FILE' and not n.image.packed_file:
                        p = bpy.path.abspath(n.image.filepath)
                        if not os.path.exists(p):
                            add("error", o.name, f"texture file missing: {n.image.filepath}")
        if degen:
            add("warning", o.name, f"{degen} zero-area faces (removed as degenerates in Unreal)")
        if loose:
            add("warning", o.name, f"{loose} loose vertices")
        if nonman:
            add("warning", o.name, f"{nonman} non-manifold edges (fine for open cards; check for holes and internal faces)")
        if ngons:
            add("recommendation", o.name, f"{ngons} n-gons; triangulate in Blender (temporary modifier) for a deterministic result")
        keys = me.shape_keys.key_blocks if me.shape_keys else []
        mods = [m for m in o.modifiers if m.show_viewport]
        other = [m.name for m in mods if m.type != 'ARMATURE']
        if keys and other:
            add("error", o.name, f"shape keys + non-Armature modifiers {other}: export drops the shape keys; apply the modifiers first")
        elif other:
            add("recommendation", o.name, f"modifiers {other} are exported evaluated with viewport settings")
        for m in mods:
            if m.type == 'ARMATURE' and (m.object is None or m.object.name not in names):
                add("error", o.name, f"Armature modifier '{m.name}' targets {m.object.name if m.object else None}, not an exported armature")
    return out

if __name__ == "__main__" and bpy.app.background:
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    rep = validate(argv[0] if argv else COLLECTION)
    import json
    print("VALIDATION " + json.dumps(rep))
    if rep["error"]:
        sys.exit(1)
else:
    result = validate(COLLECTION)
    result["counts"] = {k: len(v) for k, v in result.items()}
