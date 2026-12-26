"""Give the scenery that is scattered many times simpler versions for far away.

Run after importing or rebuilding any of these meshes, because an import drops them:
    UnrealEditor-Cmd <full path to Duck.uproject> -ExecutePythonScript=<full path to this file> -unattended -RenderOffscreen
"""
import unreal as ue

# Name: (share of triangles, screen size where it takes over), nearest first. Full detail comes before these.
TREE = ((.5, .5), (.2, .22), (.07, .09))
GRASS = ((.5, .22), (.22, .09), (.09, .045))
STONE = ((.4, .4), (.12, .15), (.04, .06))
SCENERY = {
    "SM_BlackPine": TREE, "SM_AmberMaple": TREE, "SM_SnowPine": ((.5, .3), (.25, .12)),
    "SM_Sedge": GRASS, "SM_WildflowerPatch": GRASS,
    "SM_AbbeyGate": STONE, "SM_Belfry": STONE, "SM_Votive": STONE, "SM_Heartwood": ((.6, .3), (.3, .12)),
    "SM_RuinPillar": ((.4, .3), (.12, .1)), "SM_IslandRock": ((.4, .3), (.12, .1)),
}

# Unreal's Nanite renderer costs every frame once a single model uses it, and these two tiny ones gain nothing from it.
NO_NANITE = ("SM_LootPedestal", "SM_GrassClump")

library = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
for name, steps in SCENERY.items():
    path = f"/Game/Duck/Meshes/{name}"
    mesh = ue.load_asset(path)
    if not isinstance(mesh, ue.StaticMesh):
        raise RuntimeError(f"Missing mesh {path}")
    levels = [ue.StaticMeshReductionSettings(share, size) for share, size in ((1., 1.), *steps)]
    options = ue.StaticMeshReductionOptions(auto_compute_lod_screen_size=False, reduction_settings=levels)
    if library.set_lods(mesh, options) != len(levels) or not ue.EditorAssetLibrary.save_loaded_asset(mesh, False):
        raise RuntimeError(f"Could not build or save the levels of {path}")
    print("SCENERY_LODS", name, [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())])

for name in NO_NANITE:
    mesh = ue.load_asset(f"/Game/Duck/Meshes/{name}")
    settings = mesh.get_editor_property("nanite_settings")
    settings.set_editor_property("enabled", False)
    library.set_nanite_settings(mesh, settings)
    if not ue.EditorAssetLibrary.save_loaded_asset(mesh, False):
        raise RuntimeError(f"Could not save {name}")
    print("SCENERY_LODS", name, "without Nanite")
