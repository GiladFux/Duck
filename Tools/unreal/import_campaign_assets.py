"""Import all 20 Campaign static meshes from AssetsStaging/Meshes/SM_<Name>.glb into /Game/Duck/Meshes/.

Run inside Unreal Editor (outside PIE) via unreal-mcp PythonScriptingTools:
    import importlib, sys
    sys.path.insert(0, '/home/gilad/Projects/Duck/Tools/unreal')
    import import_campaign_assets
    importlib.reload(import_campaign_assets)
    import_campaign_assets.run()
"""
from pathlib import Path
import unreal as ue

ASSETS = ue.EditorAssetLibrary
MESH_FOLDER = "/Game/Duck/Meshes"
CAMPAIGN_MAT_DIR = "/Game/Duck/Materials/Campaign"

MESH_NAMES = (
    # Frostbound Mire
    "GlacierArch",
    "GlacierSpire",
    "FrozenFloe",
    "SnowPine",
    # Moonlit Cliffs & Highlands Crags
    "MoonArch",
    "MoonObelisk",
    "MoonBridgePier",
    "CragPeak",
    # Ashen Caldera
    "BasaltCluster",
    "CalderaGate",
    "VolcanicVent",
    # Malcor's Obsidian Spire
    "SpireButtress",
    "SpireGate",
    "CrowThrone",
    # Bosses & Attachments
    "BossGlacierRook",
    "Rook_ShieldL",
    "Rook_ShieldR",
    "BossMalcor",
    "Malcor_WingL",
    "Malcor_WingR",
)

COMPLEX_AS_SIMPLE_MESHES = {
    "GlacierArch",
    "GlacierSpire",
    "FrozenFloe",
    "MoonArch",
    "MoonObelisk",
    "MoonBridgePier",
    "CragPeak",
    "BasaltCluster",
    "CalderaGate",
    "VolcanicVent",
    "SpireButtress",
    "SpireGate",
    "CrowThrone",
}

SNOW_PINE_CAPSULES = (
    ((0.0, 0.0, 88.0), 58.0, 135.0),
    ((0.0, 0.0, 240.0), 42.0, 230.0),
)

SLOT_MAP = {
    "FrostStone": f"{CAMPAIGN_MAT_DIR}/MI_FrostStone",
    "FrostIce": f"{CAMPAIGN_MAT_DIR}/MI_FrostIce",
    "FrostSnow": f"{CAMPAIGN_MAT_DIR}/MI_FrostSnow",
    "FrostGlow": f"{CAMPAIGN_MAT_DIR}/MI_FrostGlow",
    "FrostBark": f"{CAMPAIGN_MAT_DIR}/MI_FrostBark",
    "FrostPine": f"{CAMPAIGN_MAT_DIR}/MI_FrostPine",
    "MoonSlate": f"{CAMPAIGN_MAT_DIR}/MI_MoonSlate",
    "MoonTrim": f"{CAMPAIGN_MAT_DIR}/MI_MoonTrim",
    "MoonGlow": f"{CAMPAIGN_MAT_DIR}/MI_MoonGlow",
    "CragRock": f"{CAMPAIGN_MAT_DIR}/MI_HighlandsCrag",
    "CragTop": f"{CAMPAIGN_MAT_DIR}/MI_HighlandsCragTop",
    "CalderaBasalt": f"{CAMPAIGN_MAT_DIR}/MI_CalderaBasalt",
    "CalderaObsidian": f"{CAMPAIGN_MAT_DIR}/MI_CalderaObsidian",
    "CalderaLava": f"{CAMPAIGN_MAT_DIR}/MI_CalderaLava",
    "SpireObsidian": f"{CAMPAIGN_MAT_DIR}/MI_SpireObsidian",
    "SpirePlum": f"{CAMPAIGN_MAT_DIR}/MI_SpirePlum",
    "SpireGold": f"{CAMPAIGN_MAT_DIR}/MI_SpireGold",
    "SpireGlow": f"{CAMPAIGN_MAT_DIR}/MI_SpireGlow",
    "RookArmor": f"{CAMPAIGN_MAT_DIR}/MI_RookArmor",
    "RookIce": f"{CAMPAIGN_MAT_DIR}/MI_RookIce",
    "RookGold": f"{CAMPAIGN_MAT_DIR}/MI_RookGold",
    "MalcorObsidian": f"{CAMPAIGN_MAT_DIR}/MI_MalcorObsidian",
    "MalcorGold": f"{CAMPAIGN_MAT_DIR}/MI_MalcorGold",
    "MalcorPlum": f"{CAMPAIGN_MAT_DIR}/MI_MalcorPlum",
    "BossCore": "/Game/Duck/Materials/Instances/MI_BossCore",
}


def _make_capsule(center, radius, length):
    elem = ue.KSphylElem()
    elem.set_editor_property("center", ue.Vector(float(center[0]), float(center[1]), float(center[2])))
    elem.set_editor_property("rotation", ue.Rotator(0.0, 0.0, 0.0))
    elem.set_editor_property("radius", float(radius))
    elem.set_editor_property("length", float(length))
    return elem


def import_glb(name):
    project_dir = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
    glb_path = project_dir / "AssetsStaging" / "Meshes" / f"SM_{name}.glb"
    if not glb_path.exists():
        raise FileNotFoundError(f"Missing staged GLB: {glb_path}")

    pipeline = ue.InterchangeGenericAssetsPipeline()
    pipeline.material_pipeline.import_materials = False
    pipeline.mesh_pipeline.build_nanite = False
    pipeline.common_meshes_properties.recompute_normals = False
    pipeline.asset_type_sub_folders = False
    pipeline.scene_name_sub_folder = False
    pipeline.use_source_name_for_asset = True

    params = ue.ImportAssetParameters()
    params.is_automated = True
    params.replace_existing = True
    pipe_path = ue.SoftObjectPath()
    pipe_path.import_text(pipeline.get_path_name())
    params.override_pipelines = [pipe_path]

    manager = ue.InterchangeManager.get_interchange_manager_scripted()
    source = manager.create_source_data(str(glb_path))
    imported = manager.import_asset(MESH_FOLDER, source, params)
    meshes = [obj for obj in imported if isinstance(obj, ue.StaticMesh)]
    if len(meshes) != 1:
        raise RuntimeError(f"Expected 1 StaticMesh from {glb_path.name}, got {len(meshes)}: {[m.get_path_name() for m in meshes]}")

    mesh = meshes[0]
    expected_path = f"{MESH_FOLDER}/SM_{name}.SM_{name}"
    if mesh.get_path_name() != expected_path:
        raise RuntimeError(f"Unexpected asset path {mesh.get_path_name()} != {expected_path}")
    return mesh


def bind_materials(mesh, name):
    bound = []
    for i, slot in enumerate(mesh.static_materials):
        raw = str(slot.get_editor_property("imported_material_slot_name"))
        key = raw.removeprefix("M_")
        target_path = SLOT_MAP.get(key)
        if not target_path:
            all_slots = [str(s.get_editor_property("imported_material_slot_name")) for s in mesh.static_materials]
            raise RuntimeError(f"Unmapped material slot '{raw}' (key='{key}') on SM_{name}; all slots={all_slots}")
        mat = ASSETS.load_asset(target_path)
        if not mat:
            raise RuntimeError(f"Missing material asset {target_path} for slot '{raw}' on SM_{name}")
        mesh.set_material(i, mat)
        bound.append((raw, mat.get_name()))
    if not bound:
        raise RuntimeError(f"No material slots found on SM_{name}")
    return bound


def configure_collision(mesh, name):
    sm_sub = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    mesh.modify()
    body = mesh.get_editor_property("body_setup")
    if not body:
        raise RuntimeError(f"Missing BodySetup on SM_{name}")
    body.modify()

    if name == "SnowPine":
        agg = ue.KAggregateGeom()
        agg.set_editor_property("sphyl_elems", [_make_capsule(c, r, l) for c, r, l in SNOW_PINE_CAPSULES])
        body.set_editor_property("agg_geom", agg)
        body.set_editor_property("collision_trace_flag", ue.CollisionTraceFlag.CTF_USE_DEFAULT)
        sm_sub.set_collision_complexity(mesh, ue.CollisionTraceFlag.CTF_USE_DEFAULT)
    elif name in COMPLEX_AS_SIMPLE_MESHES:
        body.set_editor_property("collision_trace_flag", ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        sm_sub.set_collision_complexity(mesh, ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    else:
        body.set_editor_property("collision_trace_flag", ue.CollisionTraceFlag.CTF_USE_DEFAULT)
        sm_sub.set_collision_complexity(mesh, ue.CollisionTraceFlag.CTF_USE_DEFAULT)


def inspect_mesh(mesh):
    sm_sub = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    body = mesh.get_editor_property("body_setup")
    agg = body.get_editor_property("agg_geom")
    bb = mesh.get_bounding_box()
    size = [round(bb.max.x - bb.min.x, 1), round(bb.max.y - bb.min.y, 1), round(bb.max.z - bb.min.z, 1)]
    slots = []
    for s in mesh.static_materials:
        mat = s.material_interface
        mat_name = mat.get_name() if mat else None
        if not mat or "WorldGridMaterial" in mat.get_path_name():
            raise RuntimeError(f"Invalid/default material on {mesh.get_name()}: {mat}")
        slots.append([str(s.get_editor_property("imported_material_slot_name")), mat_name])
    info = {
        "bounds_min": [round(bb.min.x, 1), round(bb.min.y, 1), round(bb.min.z, 1)],
        "bounds_max": [round(bb.max.x, 1), round(bb.max.y, 1), round(bb.max.z, 1)],
        "size_cm": size,
        "tris": sm_sub.get_number_triangles(mesh, 0) if hasattr(sm_sub, "get_number_triangles") else None,
        "nanite": bool(mesh.get_editor_property("nanite_settings").get_editor_property("enabled")),
        "trace_flag": str(body.get_editor_property("collision_trace_flag")),
        "simple_count": sm_sub.get_simple_collision_count(mesh),
        "slots": slots,
    }
    if mesh.get_name() == "SM_SnowPine":
        info["sphyl_elems"] = [
            {
                "center": [round(e.get_editor_property("center").x, 1), round(e.get_editor_property("center").y, 1), round(e.get_editor_property("center").z, 1)],
                "radius": round(float(e.get_editor_property("radius")), 1),
                "length": round(float(e.get_editor_property("length")), 1),
            }
            for e in agg.get_editor_property("sphyl_elems")
        ]
        if info["simple_count"] != 2 or len(info["sphyl_elems"]) != 2:
            raise RuntimeError(f"SM_SnowPine expected 2 trunk capsules, got {info}")
    return info


def import_one(name):
    mesh = import_glb(name)
    bind_materials(mesh, name)
    configure_collision(mesh, name)
    if not ASSETS.save_loaded_asset(mesh, False):
        raise RuntimeError(f"Failed to save SM_{name}")
    return inspect_mesh(mesh)


def run():
    results = {}
    for name in MESH_NAMES:
        results[f"SM_{name}"] = import_one(name)
    return results


if __name__ == "__main__":
    ue.log(str(run()))
