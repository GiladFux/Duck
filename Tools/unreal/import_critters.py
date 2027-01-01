"""Import the meshes of build_critters.py and the sounds of generate_combat_sfx.py.

Run with the editor closed:
  UnrealEditor-Cmd Duck.uproject -run=pythonscript -script="Tools/unreal/import_critters.py"
"""
import sys
from pathlib import Path

import unreal as ue

PROJECT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
sys.path.insert(0, str(PROJECT / "Tools" / "unreal"))
from import_sanctum import import_mesh  # noqa: E402

MESHES = ("EnemyBeetle", "Beetle_WingL", "Beetle_WingR", "Beetle_Mirror", "EnemyBell", "Bell_Chime", "EnemyPuffer",
          "Shot_Obsidian", "Shot_Rubble", "Shot_Magma", "Shot_Prism", "Shot_Wisp", "Shot_Ember", "Shot_Acid", "Borer_Ball")
SOUNDS = """PunchHit DiveFlip DiveLand HookFire PunchCharge PunchHum PunchFull PunchThrow RiftLeave RealmFall RealmLand RevolverShot RevolverReload DeadeyeShot StarSalvo SunBolt
ScytheCut ScytheThrow PhantomStep SporeSpit FlaskThrow FlaskBreak EpidemicBloom ChargerSnort ChargerRush BoulderHeave BoulderThrow
ObsidianShatter RubbleHit PrismShot PrismHit LanternCast ClawSwipe JackalBark EmberBreath FrostBreath PounceLand MothlingCall HexRitual
MagmaSpit MagmaSplash BorerDig BorerErupt TenguDive SentinelLeap MirrorReflect ShellOpen ShardFan BellSwing BellToll BellBreak WardChime
AcidSpit AcidSplash BorerCurl BorerBounce MirrorCharge MirrorRay ShieldClap TenguScreech ThunderStrike
PufferFuse PufferBoom ChestUnlock BigChestOpen LargeChestOpen LootFallCommon LootFallRare LootFallEpic LootFallLegendary LootCommon LootRare LootEpic LootLegendary ChestEmpty SacrificeRise SacrificeClaim""".split()
LOOPS = ("PunchHum",)


def import_sounds():
    folder = "/Game/Duck/Audio"
    tasks = []
    for name in SOUNDS:
        wav = PROJECT / "AssetsStaging" / "Audio" / f"SFX_{name}.wav"
        if not wav.is_file():
            raise FileNotFoundError(wav)
        task = ue.AssetImportTask()
        task.filename = str(wav)
        task.destination_path = folder
        task.destination_name = f"SFX_{name}"
        task.replace_existing = True
        task.automated = True
        task.save = False
        tasks.append(task)
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for name in SOUNDS:
        wave = ue.load_asset(f"{folder}/SFX_{name}")
        if not isinstance(wave, ue.SoundWave):
            raise RuntimeError(f"No sound SFX_{name}")
        wave.set_editor_property("looping", name in LOOPS)
        if not ue.EditorAssetLibrary.save_loaded_asset(wave, False):
            raise RuntimeError(f"Could not save SFX_{name}")
    return len(SOUNDS)


def clean_spring_drum():
    """Spring Drum shortens cooldowns now. Its asset still holds the old dash effect."""
    drum = ue.load_asset("/Game/Duck/Data/Relics/DA_Relic_SpringDrum")
    if drum and len(drum.get_editor_property("procs")):
        drum.set_editor_property("procs", [])
        ue.EditorAssetLibrary.save_loaded_asset(drum, False)
        return "cleaned"
    return "ok"


for mesh in MESHES:
    ue.log("CRITTERS " + str(import_mesh(mesh)))
ue.log(f"CRITTERS sounds {import_sounds()}")
ue.log(f"CRITTERS spring drum {clean_spring_drum()}")
