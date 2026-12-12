"""Run inside Blender (execute_blender_code). Template: edit OUT_DIR and names.
Exports the selected skeletal mesh + armature with the settings Unreal needs.
Set `result` to a dict, as the Blender MCP requires.

KIND = "skeletal" (default, the original behaviour): armature + visible meshes, no animation.
KIND = "static":   visible meshes (+ SOCKET_ empties), no armature, no animation.
KIND = "anim":     armature only, baked animation of the active action (ANIM_ALL_ACTIONS
                   = True exports every action as its own take).
Settings and reasons: references/settings-reference.md. Validate first with
scripts/validate_blender.py; check the file afterwards with fbx_inspect.py --check."""
import bpy, os

OUT_DIR = r"C:\path\to\new_export_folder"   # new folder, never the one Unreal already imported from
FILE = "SK_Model.fbx"
KIND = "skeletal"                             # "skeletal" | "static" | "anim"
ARMATURE = "root"                             # Layout B (object root, no bone root); "Armature" for Layout A
ANIM_ALL_ACTIONS = False

os.makedirs(OUT_DIR, exist_ok=True)
sc = bpy.context.scene
assert abs(sc.unit_settings.scale_length - 0.01) < 1e-6, "Scene must be cm (Unit Scale 0.01)"

meshes = [o for o in bpy.data.objects if o.type == 'MESH' and o.visible_get()] if KIND != "anim" else []
arm = bpy.data.objects[ARMATURE] if KIND != "static" else None
empties = [o for o in bpy.data.objects if o.type == 'EMPTY' and o.name.startswith("SOCKET_")] if KIND == "static" else []
mods = []
for o in meshes:                              # temporary triangulation
    if o.name.startswith(("UCX_", "UBX_", "UCP_", "USP_")): continue
    m = o.modifiers.new("TMP_TRI", 'TRIANGULATE'); mods.append((o, m))
bpy.ops.object.select_all(action='DESELECT')
for o in meshes + empties + ([arm] if arm else []):
    o.select_set(True)
bpy.context.view_layer.objects.active = arm or (meshes[0] if meshes else None)
kw = dict(
    filepath=os.path.join(OUT_DIR, FILE),
    use_selection=True, global_scale=1.0, apply_unit_scale=True,
    apply_scale_options='FBX_SCALE_ALL',
    axis_forward='-Z', axis_up='Y',
    use_space_transform=True, bake_space_transform=False,
    mesh_smooth_type='FACE', add_leaf_bones=False,
    primary_bone_axis='Y', secondary_bone_axis='X', armature_nodetype='NULL',
    use_armature_deform_only=True, bake_anim=False,
    object_types={'ARMATURE', 'MESH'},
)
if KIND == "static":
    kw.update(object_types={'MESH', 'EMPTY'})
elif KIND == "anim":
    kw.update(object_types={'ARMATURE'}, bake_anim=True, bake_anim_use_all_bones=True,
              bake_anim_use_nla_strips=False, bake_anim_use_all_actions=ANIM_ALL_ACTIONS,
              bake_anim_force_startend_keying=True, bake_anim_step=1.0, bake_anim_simplify_factor=0.0)
try:
    bpy.ops.export_scene.fbx(**kw)
finally:
    for o, m in mods:
        o.modifiers.remove(m)
result = {"exported": kw["filepath"], "kind": KIND, "meshes": len(meshes),
          "next": "python -I scripts/fbx_inspect.py <file> --check and expect RESULT OK"}
