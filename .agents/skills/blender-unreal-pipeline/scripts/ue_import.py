"""Unreal Editor Python: legacy FBX import with explicit options, plus read-only snapshots.

Run in the editor (Output Log > Python, `py "ue_import.py"`), from init_unreal.py, or headless:
  UnrealEditor-Cmd.exe Proj.uproject -run=pythonscript -script="ue_import.py"
The Unreal MCP in this setup cannot run editor Python or pass these options, so this file is
the route for what the MCP `import_file` tools cannot do: Import Morph Targets, animation-only
FBX, Force Front XAxis / Convert Scene Unit / normal method, replace-existing imports.

STATUS: API names follow the Unreal Python API pages for 5.6/5.7 (FbxImportUI,
FbxStaticMeshImportData, FbxSkeletalMeshImportData, AssetImportTask, StaticMeshEditorSubsystem).
Not executed in this research environment. Check the Output Log after an import for
`FbxFactory` vs `LogInterchange` (which importer ran is not documented for AssetImportTask),
and confirm names with dir() on your engine version.

Example:
  import ue_import as u
  before = u.snapshot_static("/Game/Props/SM_Crate.SM_Crate")
  u.import_fbx("D:/exports/SM_Crate.fbx", "/Game/Props", "static", first_import=False)
  print(u.diff(before, u.snapshot_static("/Game/Props/SM_Crate.SM_Crate")))"""
import unreal

def fbx_options(kind, skeleton=None, first_import=True, morphs=True, force_front=False):
    """kind: 'static' | 'skeletal' | 'skeletal_anim' (mesh + clips) | 'anim' (clips only, skeleton required)."""
    ui = unreal.FbxImportUI()
    ui.set_editor_property('import_mesh', kind != 'anim')
    ui.set_editor_property('import_materials', first_import and kind != 'anim')
    ui.set_editor_property('import_textures', first_import and kind != 'anim')
    ui.set_editor_property('import_animations', kind in ('anim', 'skeletal_anim'))
    if kind == 'static':
        ui.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_STATIC_MESH)
        d = ui.static_mesh_import_data
        for k, v in dict(combine_meshes=False, auto_generate_collision=False, one_convex_hull_per_ucx=True,
                         generate_lightmap_u_vs=False, remove_degenerates=True, import_uniform_scale=1.0,
                         convert_scene=True, force_front_x_axis=force_front,
                         reorder_material_to_fbx_order=False).items():
            d.set_editor_property(k, v)
        d.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
        d.set_editor_property('normal_generation_method', unreal.FBXNormalGenerationMethod.MIKK_T_SPACE)
        return ui
    if kind == 'anim' and skeleton is None:
        raise ValueError("animation-only import needs the mesh's own Skeleton")
    ui.set_editor_property('mesh_type_to_import',
                           unreal.FBXImportType.FBXIT_ANIMATION if kind == 'anim' else unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    if skeleton is not None:
        ui.set_editor_property('skeleton', skeleton)
    if kind != 'anim':
        ui.set_editor_property('create_physics_asset', first_import)
        d = ui.skeletal_mesh_import_data
        for k, v in dict(import_morph_targets=morphs, use_t0_as_ref_pose=False, update_skeleton_reference_pose=False,
                         import_uniform_scale=1.0, convert_scene=True, force_front_x_axis=force_front).items():
            d.set_editor_property(k, v)
    return ui

def import_fbx(fbx, dest, kind, skeleton=None, first_import=True, morphs=True, force_front=False):
    """Import (or replace in place, keeping references) one FBX. Returns imported object paths.
    replace_existing=True is documented as overwrite; reimport stability is not yet verified here."""
    t = unreal.AssetImportTask()
    for k, v in dict(filename=fbx, destination_path=dest, automated=True, replace_existing=True, save=False).items():
        t.set_editor_property(k, v)
    t.set_editor_property('options', fbx_options(kind, skeleton, first_import, morphs, force_front))
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    return list(t.get_editor_property('imported_object_paths'))

def snapshot_static(path):
    """Read-only numbers to compare before and after a reimport."""
    m = unreal.EditorAssetLibrary.load_asset(path)
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    b = m.get_bounds()
    return dict(extent=[round(b.box_extent.x, 3), round(b.box_extent.y, 3), round(b.box_extent.z, 3)],
                origin=[round(b.origin.x, 3), round(b.origin.y, 3), round(b.origin.z, 3)],
                tris=m.get_num_triangles(0), lods=sub.get_lod_count(m), uvs=sub.get_num_uv_channels(m, 0),
                convex=sub.get_convex_collision_count(m), simple=sub.get_simple_collision_count(m),
                slots=[str(s.get_editor_property('material_slot_name')) for s in m.get_editor_property('static_materials')],
                src=m.get_editor_property('asset_import_data').get_first_filename())

def snapshot_skeletal(path):
    m = unreal.EditorAssetLibrary.load_asset(path)
    b = m.get_bounds()
    return dict(extent=[round(b.box_extent.x, 3), round(b.box_extent.y, 3), round(b.box_extent.z, 3)],
                morphs=sorted(str(n) for n in m.get_all_morph_target_names()), sockets=m.num_sockets())

def diff(before, after, tol=0.005):
    """Return a list of regressions: slot order/name, counts, or extent change above tol (0.5%)."""
    out = []
    for k in before:
        a, b = before[k], after.get(k)
        if k == 'extent':
            if any(abs(x - y) > tol * max(abs(x), 1e-6) for x, y in zip(a, b)): out.append(f"extent {a} -> {b}")
        elif k != 'src' and a != b:
            out.append(f"{k}: {a} -> {b}")
    return out
