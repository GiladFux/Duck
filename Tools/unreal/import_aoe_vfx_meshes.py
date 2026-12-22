"""Import the 7 stylized AoE 3D VFX GLB meshes into /Game/Duck/Meshes/ outside PIE."""
from pathlib import Path
import runpy
import unreal as ue

MESH_FOLDER = "/Game/Duck/Meshes"
MI_FOLDER = "/Game/Duck/Materials/Instances"
MASTER_STYLIZED = "/Game/Duck/Materials/M_DuckStylized"
PROP_EMISSIVE = "/Game/Duck/VFX/M_VfxPropEmissive"
PROP_DARKCORE = "/Game/Duck/VFX/M_VfxPropDarkCore"

SUFFIXES = (
    "VfxSingularity",
    "VfxMushroomCluster",
    "VfxMeteorRock",
    "VfxEarthSpikes",
    "VfxIceSpikes",
    "VfxVoidSpire",
    "VfxLightningSpear",
)

# Stylized MaterialInstance colors for non-emissive / organic base slots on the 3D VFX meshes.
STYLIZED_MI_SPECS = {
    "M_VfxMushroomCap":  ((0.06, 0.44, 0.24, 1.0), (0.14, 0.85, 0.48, 1.0), 0.35, 0.0, 0.45),
    "M_VfxMushroomStem": ((0.56, 0.68, 0.50, 1.0), (0.18, 0.55, 0.30, 1.0), 0.58, 0.0, 0.15),
    "M_VfxMeteorRock":   ((0.10, 0.07, 0.06, 1.0), (1.00, 0.34, 0.06, 1.0), 0.72, 0.05, 0.65),
    "M_VfxStoneBody":    ((0.06, 0.055, 0.055, 1.0), (0.95, 0.36, 0.06, 1.0), 0.82, 0.08, 0.12),
    "M_VfxIceCore":      ((0.10, 0.48, 0.88, 1.0), (0.42, 0.88, 1.00, 1.0), 0.14, 0.16, 0.48),
}


def get_or_make_mi(slot_name: str, spec: tuple):
    base_col, em_col, rough, metal, em_int = spec
    mi_name = f"MI_{slot_name.removeprefix('M_')}"
    mi_path = f"{MI_FOLDER}/{mi_name}"
    assets = ue.EditorAssetLibrary
    mel = ue.MaterialEditingLibrary
    parent = ue.load_asset(MASTER_STYLIZED)
    if not parent:
        raise RuntimeError(f"Missing master material {MASTER_STYLIZED}")
    if assets.does_asset_exist(mi_path):
        mi = ue.load_asset(mi_path)
    else:
        mi = ue.AssetToolsHelpers.get_asset_tools().create_asset(
            mi_name, MI_FOLDER, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew()
        )
    mel.set_material_instance_parent(mi, parent)
    mel.set_material_instance_vector_parameter_value(mi, "BaseColor", ue.LinearColor(*base_col))
    mel.set_material_instance_vector_parameter_value(mi, "AccentColor", ue.LinearColor(*em_col))
    mel.set_material_instance_vector_parameter_value(mi, "EmissiveColor", ue.LinearColor(*em_col))
    mel.set_material_instance_scalar_parameter_value(mi, "Roughness", rough)
    mel.set_material_instance_scalar_parameter_value(mi, "Metallic", metal)
    mel.set_material_instance_scalar_parameter_value(mi, "EmissiveIntensity", em_int)
    for detail_param in ("DetailAlbedoStrength", "DetailNormalStrength", "DetailRoughnessStrength"):
        mel.set_material_instance_scalar_parameter_value(mi, detail_param, 0.0)
    mel.update_material_instance(mi)
    assets.save_loaded_asset(mi, False)
    return mi


def import_all():
    if ue.get_editor_subsystem(ue.LevelEditorSubsystem).is_in_play_in_editor():
        raise RuntimeError("Stop PIE before importing VFX meshes")

    root = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
    import_glb = runpy.run_path(str(root / "Tools/unreal/import_sanctum.py"))["import_glb"]
    sm_sub = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)

    mat_emissive = ue.load_asset(PROP_EMISSIVE)
    mat_darkcore = ue.load_asset(PROP_DARKCORE)
    if not mat_emissive or not mat_darkcore:
        raise RuntimeError("Missing M_VfxPropEmissive or M_VfxPropDarkCore")

    slot_materials = {
        "M_VfxDarkCore": mat_darkcore,
        "M_VfxGlowPrimary": mat_emissive,
        "M_VfxGlowSecondary": mat_emissive,
        "M_VfxMushroomGlow": mat_emissive,
    }
    for name, spec in STYLIZED_MI_SPECS.items():
        slot_materials[name] = get_or_make_mi(name, spec)

    results = []
    for suffix in SUFFIXES:
        mesh = import_glb(suffix)
        if not mesh or not isinstance(mesh, ue.StaticMesh):
            raise RuntimeError(f"Failed to import SM_{suffix}")

        if sm_sub and sm_sub.get_simple_collision_count(mesh):
            sm_sub.remove_collisions(mesh)
        nanite = mesh.get_editor_property("nanite_settings")
        if nanite.get_editor_property("enabled"):
            nanite.set_editor_property("enabled", False)
            mesh.set_editor_property("nanite_settings", nanite)
        mesh.set_editor_property("light_map_resolution", 32)

        slot_summary = []
        for idx, sm in enumerate(mesh.static_materials):
            sname = str(sm.material_slot_name)
            target_mat = slot_materials.get(sname)
            if target_mat:
                mesh.set_material(idx, target_mat)
            slot_summary.append(f"{idx}:{sname}->{target_mat.get_name() if target_mat else 'KEEP'}")

        if not ue.EditorAssetLibrary.save_loaded_asset(mesh, False):
            raise RuntimeError(f"Failed to save SM_{suffix}")

        b = mesh.get_bounding_box()
        sz = (round(b.max.x - b.min.x, 1), round(b.max.y - b.min.y, 1), round(b.max.z - b.min.z, 1))
        results.append(f"SM_{suffix} size_cm={sz} slots=[{', '.join(slot_summary)}]")

    return "\n".join(results)


if __name__ == "__main__":
    print(import_all())
