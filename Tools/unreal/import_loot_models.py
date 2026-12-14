"""Import the staged Duck loot meshes in Unreal Editor. Run import_icons() separately."""
import json
from pathlib import Path
import re
import runpy

import unreal as ue


project = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
scripts = project / "Tools/unreal"
assets = ue.EditorAssetLibrary
mel = ue.MaterialEditingLibrary
materials = "/Game/Duck/Materials"


def _names():
    if ue.get_editor_subsystem(ue.LevelEditorSubsystem).is_in_play_in_editor():
        raise RuntimeError("Stop PIE before importing loot")
    sources = sorted((project / "AssetsStaging/Meshes").glob("SM_Loot_*.glb"))
    names = [p.stem.removeprefix("SM_Loot_") for p in sources]
    if len({n.lower() for n in names}) != 24 or len(names) != 24 or not all(names):
        raise RuntimeError(f"Expected 24 unique SM_Loot_*.glb files, found {names}")
    return names


def _linear(hex_rgb):
    if not re.fullmatch(r"[0-9A-Fa-f]{6}", hex_rgb):
        raise ValueError(f"Invalid sRGB color: {hex_rgb}")
    rgb = [v / 255.0 for v in bytes.fromhex(hex_rgb)]
    return ue.LinearColor(*(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
                            for c in rgb), 1.0)


def _save(asset):
    if not assets.save_loaded_asset(asset, False):
        raise RuntimeError(f"Failed to save {asset.get_path_name()}")


def _enamel():
    graph = runpy.run_path(str(scripts / "build_field_materials.py"))
    mat = graph["material"](materials + "/M_LootEnamel")
    node, output = graph["node"], graph["output"]
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_DEFAULT_LIT)
    tint = node(mat, "VectorParameter", -580, -140, parameter_name="Tint",
                default_value=ue.LinearColor(1, 1, 1, 1))
    glow = node(mat, "Multiply", -250, 320, const_b=0.25)
    graph["link"](tint, glow, "A")
    output(tint, "BASE_COLOR")
    output(node(mat, "Constant", -250, 40, r=0.12), "METALLIC")
    output(node(mat, "Constant", -250, 170, r=0.5), "ROUGHNESS")
    output(glow, "EMISSIVE_COLOR")
    mel.recompile_material(mat)
    _save(mat)
    return mat


def _instances():
    palette = json.loads((project / "Tools/blender/loot_palette.json").read_text())
    if not palette or not all(re.fullmatch(r"[a-z][a-z0-9_]*", key) for key in palette):
        raise ValueError("Expected a nonempty palette with lowercase slot names")
    colors = {key: _linear(value) for key, value in palette.items()}
    parent = _enamel()
    folder = materials + "/Instances"
    bindings = {}
    for key, tint in colors.items():
        name = "MI_Loot_" + key
        path = f"{folder}/{name}"
        mi = (assets.load_asset(path) if assets.does_asset_exist(path) else
              ue.AssetToolsHelpers.get_asset_tools().create_asset(
                  name, folder, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew()))
        if not isinstance(mi, ue.MaterialInstanceConstant):
            raise RuntimeError(f"Expected material instance at {path}")
        mel.set_material_instance_parent(mi, parent)
        if not mel.set_material_instance_vector_parameter_value(mi, "Tint", tint):
            raise RuntimeError(f"Failed to set Tint on {path}")
        mel.update_material_instance(mi)
        _save(mi)
        bindings["M_Loot_" + key] = mi
    return bindings


def build():
    names = _names()
    import_glb = runpy.run_path(str(scripts / "import_sanctum.py"))["import_glb"]
    bindings = _instances()
    report = {}
    for name in names:
        mesh = import_glb("Loot_" + name)
        box = mesh.get_bounding_box()
        size = box.max - box.min
        longest = max(size.x, size.y, size.z)
        if not 63.0 <= longest <= 77.0 or min(size.x, size.y, size.z) <= 0:
            raise RuntimeError(f"Unexpected bounds in cm on {name}: {size}")
        slots = [str(s.get_editor_property("imported_material_slot_name")) for s in mesh.static_materials]
        if not slots or any(key not in bindings for key in slots):
            raise RuntimeError(f"Invalid material slots on {name}: {slots}")
        for i, key in enumerate(slots):
            mesh.set_material(i, bindings[key])
            if mesh.get_material(i) != bindings[key]:
                raise RuntimeError(f"Failed to bind {name} slot {i} ({key})")
        _save(mesh)
        report[name] = {"max_cm": round(longest, 2), "slots": len(slots)}
    return report


def import_icons():
    """Refresh only the 24 textures paired with the staged meshes."""
    folder = project / "AssetsStaging/Textures/Icons"
    sources = [folder / f"T_Icon_{name}.png" for name in _names()]
    missing = [p.name for p in sources if not p.is_file()]
    if missing:
        raise FileNotFoundError(f"Missing loot icons: {missing}")
    importer = runpy.run_path(str(scripts / "import_duck_icons.py"))
    return importer["import_sources"](sources)


if __name__ == "__main__":
    ue.log(str(build()))
