"""Run build() for the original chest release or build(heirlooms) for the second relic set."""
import configparser
from pathlib import Path
import runpy
import unreal as ue

root = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
scripts = root / 'Tools/unreal'
loot = runpy.run_path(str(scripts / 'import_loot_models.py'))
assets = ue.EditorAssetLibrary
mel = ue.MaterialEditingLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
palette = {'Navy': '10233B', 'Teal': '078D88', 'Brass': 'F6B84B', 'Crystal': '53FCFF', 'Ivory': 'FFE7A2'}
relics = {
    'RiptideComb': ('RC', 'OnDodge', 'UNDERTOW', (.04, .92, .78)),
    'TollkeepersCoin': ('TC', 'OnKill', 'DISTANT_BOUNTY', (1, .55, .06)),
    'HourglassPearl': ('HP', 'OnCrit', 'BORROWED_TIME', (.63, .28, 1)),
    'KingsKite': ('KK', 'OnHit', 'AIR_REBOUND', (1, .08, .13)),
}

heirlooms = {
    'GaleFan': ('GF', 'OnDodge', 'WIND_SWEEP', (0.03, 0.95, 0.78)),
    'GlassCrown': ('GC', 'OnDamaged', 'LAST_GLEAM', (0.65, 0.22, 1)),
    'SpringDrum': ('SD', 'OnKill', 'QUICK_STEP', (1, 0.12, 0.04)),
    'AnchorBell': ('AB', 'OnCrit', 'REEL_IN', (0.08, 0.48, 1)),
    'BriarMirror': ('BM', 'OnDamaged', 'THORN_RETURN', (0.18, 1, 0.28)),
}


def chest_materials():
    folder = '/Game/Duck/Materials/Instances'
    parent = assets.load_asset('/Game/Duck/Materials/M_LootEnamel')
    for key, color in palette.items():
        name = 'MI_Equipment' + key
        path = folder + '/' + name
        mi = (assets.load_asset(path) if assets.does_asset_exist(path) else
              tools.create_asset(name, folder, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew()))
        mel.set_material_instance_parent(mi, parent)
        if not mel.set_material_instance_vector_parameter_value(mi, 'Tint', loot['_linear'](color)):
            raise RuntimeError(path)
        mel.update_material_instance(mi)
        loot['_save'](mi)


def meshes(selected, include_chest):
    if include_chest:
        chest_materials()
    import_glb = runpy.run_path(str(scripts / 'import_sanctum.py'))['import_glb']
    report = {}
    chest = ['EquipmentChest_Base', 'EquipmentChest_Lid'] if include_chest else []
    for name in chest + ['Loot_' + key for key in selected]:
        mesh = import_glb(name)
        box = mesh.get_bounding_box()
        size = box.max - box.min
        if name.startswith('Equipment'):
            if abs(box.min.z) > 1 or not 110 < size.y < 130 or len(mesh.static_materials) != 5:
                raise RuntimeError(f'Invalid chest {name}: {box}')
            if name.endswith('Lid') and (abs(box.min.x) > 1 or abs(box.max.x - 74) > 1):
                raise RuntimeError(f'Bad hinge: {box}')
        elif not 63 < max(size.x, size.y, size.z) < 77:
            raise RuntimeError(f'Bad loot scale: {box}')
        for idx, slot in enumerate(mesh.static_materials):
            key = str(slot.get_editor_property('imported_material_slot_name'))
            mi = assets.load_asset('/Game/Duck/Materials/Instances/MI_' + key.removeprefix('M_'))
            if not mi:
                raise RuntimeError(key)
            mesh.set_material(idx, mi)
        loot['_save'](mesh)
        report[name] = (str(size), len(mesh.static_materials))
    return report


def data(selected):
    config = configparser.ConfigParser(interpolation=None)
    config.read(root / 'Config/Balance/Relics.ini', encoding='utf-8-sig')
    folder = '/Game/Duck/Data/Relics'
    factory = ue.DataAssetFactory()
    factory.set_editor_property('data_asset_class', ue.DuckRelicData)
    for key, (glyph, event, kind, color) in selected.items():
        row = config['Relic.' + key]
        tint = ue.LinearColor(*color, 1)
        # UE 5.9 disallows setting EditDefaultsOnly members on a temporary struct.
        proc = ue.DuckRelicProcDefinition()
        fields = ('BaseProcChance', 'ChancePerExtraStack', 'BaseMagnitude',
                  'MagnitudePerExtraStack', 'Radius', 'InternalCooldown')
        args = ','.join(f'{k}={float(row["Proc1." + k])}' for k in fields)
        proc.import_text(f'(TriggerEventTag=(TagName="Event.Combat.{event}"),'
                         f'ProcType={kind.title().replace("_", "")},{args},VfxColor={tint.export_text()})')
        if proc.proc_type != getattr(ue.DuckRelicProcType, kind) or event not in proc.export_text():
            raise RuntimeError(key)
        name = 'DA_Relic_' + key
        path = folder + '/' + name
        obj = (assets.load_asset(path) if assets.does_asset_exist(path) else
               tools.create_asset(name, folder, ue.DuckRelicData, factory))
        obj.set_editor_property('relic_id', key)
        obj.set_editor_property('short_glyph', glyph)
        obj.set_editor_property('display_name', row['DisplayName'].strip('"'))
        obj.set_editor_property('description', row['Description'].strip('"'))
        obj.set_editor_property('accent_color', tint)
        obj.set_editor_property('rarity', getattr(ue.DuckRarity, row['Rarity'].strip('"').upper()))
        obj.set_editor_property('procs', [proc])
        loot['_save'](obj)
    return len(selected)


def build(selected=None):
    if ue.get_editor_subsystem(ue.LevelEditorSubsystem).is_in_play_in_editor():
        raise RuntimeError('Stop PIE before import')
    include_chest = selected is None
    selected = relics if include_chest else selected
    icons = [root / 'AssetsStaging/Textures/Icons' / f'T_Icon_{key}.png' for key in selected]
    return {'meshes': meshes(selected, include_chest),
            'icons': runpy.run_path(str(scripts / 'import_duck_icons.py'))['import_sources'](icons),
            'relics': data(selected)}


if __name__ == '__main__':
    ue.log(str(build()))
