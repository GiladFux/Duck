"""
Batch-import staged meshes (.glb), audio (.wav), and icons (.png) from AssetsStaging/
into /Game/Duck/{Meshes,Audio,Textures/Icons} inside Unreal Engine 5.9.

Run inside Unreal Editor (or via unreal-mcp PythonScriptingTools):
    exec(open('/home/gilad/Projects/Duck/Tools/unreal/import_staging_assets.py').read())
"""
import os
import unreal

PROJECT_ROOT = unreal.Paths.project_dir()
STAGING_ROOT = os.path.join(PROJECT_ROOT, "AssetsStaging")


def _import_folder(src_subpath: str, dest_game_path: str, extensions: tuple[str, ...]):
    src_dir = os.path.join(STAGING_ROOT, src_subpath)
    if not os.path.isdir(src_dir):
        unreal.log_warning(f"[DuckImport] Staging folder missing: {src_dir}")
        return []

    files = sorted(
        os.path.join(src_dir, f)
        for f in os.listdir(src_dir)
        if f.lower().endswith(extensions)
    )
    if not files:
        unreal.log(f"[DuckImport] No matching files in {src_dir}")
        return []

    tasks = []
    for fpath in files:
        task = unreal.AssetImportTask()
        task.filename = fpath
        task.destination_path = dest_game_path
        task.destination_name = os.path.splitext(os.path.basename(fpath))[0]
        task.replace_existing = True
        task.automated = True
        task.save = True
        tasks.append(task)

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    imported = [t.destination_path + "/" + t.destination_name for t in tasks]
    unreal.log(f"[DuckImport] Imported {len(imported)} assets into {dest_game_path}")
    return imported


def run_import():
    results = {
        "meshes": _import_folder("Meshes", "/Game/Duck/Meshes", (".glb", ".gltf", ".fbx")),
        "audio": _import_folder("Audio", "/Game/Duck/Audio", (".wav",)),
        "icons": _import_folder(os.path.join("Textures", "Icons"), "/Game/Duck/Textures/Icons", (".png", ".jpg")),
    }
    unreal.EditorAssetLibrary.save_directory("/Game/Duck", only_if_is_dirty=True, recursive=True)
    unreal.log(f"[DuckImport] Complete: {results}")
    return results


if __name__ == "__main__":
    run_import()
