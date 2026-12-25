"""Import Duck Haven, the shops, the special chests and the props of the ending after Tools/blender/build_haven.py.

Run in the editor outside PIE, or with UnrealEditor-Cmd -run=pythonscript -script=<this file> -AllowCommandletRendering.
"""
from pathlib import Path
import sys
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_haven_materials
from import_sanctum import import_glb

STALLS = [shop + rarity for shop in ('ShopStall', 'ShopCart') for rarity in ('', '_Rare', '_Epic', '_Legendary')]
NAMES = ['HavenIsland', 'HavenTrack', 'HavenVillage', 'HavenPlants', 'HavenTrees', 'HavenGrove', 'HavenWater', 'HavenFalls', 'HavenHorizon', 'RubberDuck', 'DuckFountain', *STALLS, 'SacrificeAltar', 'RaceBoard', 'RaceGate', 'RaceRing',
         'HavenPen', 'HavenBars', 'DawnEgg', 'CrowFeather',
         'TwinChest_Base', 'TwinChest_Lid', 'LargeChest_Base', 'LargeChest_Lid', 'CursedChest_Base', 'CursedChest_Lid', 'GambleChest_Base', 'GambleChest_Lid']
# Heroes walk around these, so their collision follows the model.
SOLID = {'HavenIsland', 'HavenTrack', 'HavenVillage', 'DuckFountain', *STALLS, 'SacrificeAltar', 'RaceBoard', 'HavenPen', 'HavenBars'}
FOLDERS = ('/Game/Duck/Materials/Haven/', '/Game/Duck/Materials/Highlands/', '/Game/Duck/Materials/Instances/')
assets = ue.EditorAssetLibrary


def import_model(name):
    # A reimport mixes up the slots when a model's materials changed, so the generated mesh is made anew.
    path = '/Game/Duck/Meshes/SM_' + name
    if assets.does_asset_exist(path) and not assets.delete_asset(path):
        raise RuntimeError(f'Failed to replace {name}')
    mesh = import_glb(name)
    for index, slot in enumerate(mesh.static_materials):
        key = 'MI_' + str(slot.get_editor_property('imported_material_slot_name')).removeprefix('M_')
        path = next((folder + key for folder in FOLDERS if assets.does_asset_exist(folder + key)), None)
        if not path:
            raise RuntimeError(f'{name} has no material {key}')
        mesh.set_material(index, assets.load_asset(path))
    if name in SOLID:
        mesh.get_editor_property('body_setup').set_editor_property('collision_trace_flag', ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    if not assets.save_loaded_asset(mesh, False):
        raise RuntimeError(f'Failed to save {name}')
    box = mesh.get_bounding_box()
    slots = ', '.join(str(slot.get_editor_property('imported_material_slot_name')) for slot in mesh.static_materials)
    ue.log(f'HAVEN {name}: {slots}, {box.min} to {box.max}')


if __name__ == '__main__':
    if ue.get_editor_subsystem(ue.LevelEditorSubsystem) and ue.get_editor_subsystem(ue.LevelEditorSubsystem).is_in_play_in_editor():
        raise RuntimeError('Stop playing before the import')
    build_haven_materials.build()
    for model in NAMES:
        import_model(model)
