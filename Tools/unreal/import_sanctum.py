"""Run in the editor after exporting build_sanctum.py. Import only the new roster."""
from pathlib import Path
import unreal as ue

NAMES = ('BossEclipse', 'BossCaldera', 'Caldera_Fist', 'EnemyMoth', 'Moth_WingL', 'Moth_WingR',
         'EnemyJackal', 'Jackal_LegFront', 'Jackal_LegRear', 'SanctumPier')


def import_glb(name):
    folder = "/Game/Duck/Meshes"
    src = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())) / 'AssetsStaging' / 'Meshes'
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
    path = ue.SoftObjectPath()
    path.import_text(pipeline.get_path_name())
    params.override_pipelines = [path]
    manager = ue.InterchangeManager.get_interchange_manager_scripted()
    source = manager.create_source_data(str(src / ('SM_' + name + '.glb')))
    imported = manager.import_asset(folder, source, params)
    mesh, = [obj for obj in imported if isinstance(obj, ue.StaticMesh)]
    if mesh.get_path_name() != folder + '/SM_' + name + '.SM_' + name:
        raise RuntimeError(mesh.get_path_name())
    return mesh


def import_mesh(name):
    mesh = import_glb(name)
    slots = []
    for i, slot in enumerate(mesh.static_materials):
        key = str(slot.get_editor_property('imported_material_slot_name'))
        mi = ue.load_asset('/Game/Duck/Materials/Instances/MI_' + key.removeprefix('M_'))
        if not mi:
            raise RuntimeError(f'Missing slot {key} on {name}')
        mesh.set_material(i, mi)
        slots.append(key)
    if name == 'SanctumPier':
        mesh.get_editor_property('body_setup').set_editor_property(
            'collision_trace_flag', ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    if not slots or not ue.EditorAssetLibrary.save_loaded_asset(mesh, False):
        raise RuntimeError(f'Failed to save {name}')
    return name, len(slots), str(mesh.get_bounding_box())


if __name__ == '__main__':
    for asset in NAMES:
        ue.log(str(import_mesh(asset)))
