"""Import all 7 BGM WAV tracks from AssetsStaging/Audio/Music into /Game/Duck/Audio/Music.

Run inside Unreal Editor (outside PIE) via unreal-mcp PythonScriptingTools.
Configures every imported SoundWave for seamless looping and Music sound group.
"""
from pathlib import Path
import unreal as ue

DEST_FOLDER = '/Game/Duck/Audio/Music'
TRACKS = (
    'BGM_MainMenu',
    'BGM_Stage1_Explore',
    'BGM_Stage1_Boss',
    'BGM_Stage2_Explore',
    'BGM_Stage2_Boss',
    'BGM_Stage3_Explore',
    'BGM_Stage3_Boss',
)


def run():
    src_dir = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())) / 'AssetsStaging' / 'Audio' / 'Music'
    tasks = []
    for name in TRACKS:
        wav = src_dir / f'{name}.wav'
        if not wav.exists():
            raise RuntimeError(f'Missing WAV: {wav}')
        task = ue.AssetImportTask()
        task.filename = str(wav)
        task.destination_path = DEST_FOLDER
        task.destination_name = name
        task.replace_existing = True
        task.automated = True
        task.save = False
        tasks.append(task)

    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

    results = []
    for name in TRACKS:
        asset_path = f'{DEST_FOLDER}/{name}'
        sw = ue.EditorAssetLibrary.load_asset(asset_path)
        if not sw or not isinstance(sw, ue.SoundWave):
            raise RuntimeError(f'Failed to import SoundWave: {asset_path}')
        sw.set_editor_property('looping', True)
        try:
            sw.set_editor_property('sound_group', ue.SoundGroup.SOUNDGROUP_MUSIC)
        except Exception:
            pass
        if not ue.EditorAssetLibrary.save_loaded_asset(sw, False):
            raise RuntimeError(f'Failed to save SoundWave: {asset_path}')
        results.append({
            'name': name,
            'duration': round(float(sw.get_editor_property('duration')), 1),
            'looping': bool(sw.get_editor_property('looping')),
        })
    return results


if __name__ == '__main__':
    print(run())
