"""Imports the HUD's lettering and title logo. Run outside PIE:

UnrealEditor-Cmd Duck.uproject -run=pythonscript -script=Tools/unreal/import_lettering.py
"""
from pathlib import Path

import unreal as ue

FACES = {"DuckCarved-Bold.ttf": "FF_DuckCarved_Bold", "OpenSans-Semibold.ttf": "FF_DuckSans_Semibold"}
FACE_FOLDER = "/Game/Duck/UI/Fonts/Faces"
LOGO, LOGO_FOLDER = "T_UI_Logo", "/Game/Duck/Textures/UI"


def run(source, folder, name, factory=None):
    task = ue.AssetImportTask()
    task.filename = str(source)
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    task.factory = factory
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    asset = ue.load_asset(f"{folder}/{name}")
    if not asset:
        raise RuntimeError(f"Could not import {source}")
    return asset


def main():
    staging = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())) / "AssetsStaging"
    for file, name in FACES.items():
        face = run(staging / "Fonts" / file, FACE_FOLDER, name, ue.FontFileImportFactory())
        if not isinstance(face, ue.FontFace):
            raise RuntimeError(f"{name} is a {type(face)}")
        ue.EditorAssetLibrary.save_loaded_asset(face, False)
    logo = staging / "Textures/UI" / f"{LOGO}.png"
    if logo.exists():
        texture = run(logo, LOGO_FOLDER, LOGO)
        for key, value in {"compression_settings": ue.TextureCompressionSettings.TC_EDITOR_ICON,
                           "lod_group": ue.TextureGroup.TEXTUREGROUP_UI,
                           "mip_gen_settings": ue.TextureMipGenSettings.TMGS_NO_MIPMAPS, "srgb": True}.items():
            texture.set_editor_property(key, value)
        ue.EditorAssetLibrary.save_loaded_asset(texture, False)
    ue.log("[Duck] Lettering imported")


main()
