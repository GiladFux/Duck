"""Refresh the Duck HUD icons and ability atlas in Unreal Editor outside PIE."""
from pathlib import Path

import unreal as ue


DESTINATION = "/Game/Duck/Textures/Icons"


def build():
    """Reimport staged PNGs at their existing package paths and return the saved count."""
    project = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
    folder = project / "AssetsStaging/Textures/Icons"
    sources = sorted(folder.glob("T_*.png"))
    if folder / "T_AbilityEmblems.png" not in sources:
        raise FileNotFoundError(folder / "T_AbilityEmblems.png")
    return import_sources(sources)


def import_sources(sources):
    """Keep UI texture settings identical for the loot-only and full imports."""
    settings = {
        "compression_settings": ue.TextureCompressionSettings.TC_EDITOR_ICON,
        "lod_group": ue.TextureGroup.TEXTUREGROUP_UI,
        "mip_gen_settings": ue.TextureMipGenSettings.TMGS_NO_MIPMAPS,
        "compression_no_alpha": False,
        "srgb": True,
    }
    tasks = []
    for source in sources:
        task = ue.AssetImportTask()
        task.filename = str(source)
        task.destination_path = DESTINATION
        task.destination_name = source.stem
        task.automated = True
        task.replace_existing = True
        task.save = False  # Save only after applying the HUD texture settings.
        tasks.append(task)

    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for source, task in zip(sources, tasks):
        expected = f"{DESTINATION}/{source.stem}.{source.stem}"
        objects = task.get_objects()
        if (len(objects) != 1 or not isinstance(objects[0], ue.Texture2D)
                or objects[0].get_path_name() != expected):
            raise RuntimeError(f"Expected a single Texture2D at {expected}, got {objects}")
        texture = objects[0]
        for key, value in settings.items():
            texture.set_editor_property(key, value)
        if not ue.EditorAssetLibrary.save_loaded_asset(texture, False):
            raise RuntimeError(f"Could not save {expected}")
    return len(tasks)


if __name__ == "__main__":
    ue.log(f"[Duck] Imported and saved {build()} UI textures.")
