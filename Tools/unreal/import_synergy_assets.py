"""Import and configure Duck Relic Synergy VFX meshes, SFX audio, and elemental Niagara bursts.

Run inside Unreal Editor (outside PIE) via unreal-mcp PythonScriptingTools:
    import sys
    sys.path.insert(0, '/home/gilad/Projects/Duck/Tools/unreal')
    import import_synergy_assets
    result = await import_synergy_assets.run_all(call_tool)
"""
import asyncio
from pathlib import Path
import unreal as ue

MESH_SPECS = {
    "SM_VfxCrescentWave": {
        "expected_slots": ("M_SlashCore", "M_SlashEdge"),
        "slot_materials": {
            "M_SlashCore": "/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive",
            "M_SlashEdge": "/Game/Duck/Materials/M_DuckSlashArc.M_DuckSlashArc",
        },
        "expected_size_cm": (90.0, 210.0, 18.0),
    },
    "SM_VfxArcanePrism": {
        "expected_slots": ("M_PrismCore", "M_PrismRim"),
        "slot_materials": {
            "M_PrismCore": "/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive",
            "M_PrismRim": "/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive",
        },
        "expected_size_cm": (21.6, 22.0, 34.0),
    },
}

SFX_NAMES = (
    "SFX_EnergyWaveSlash",
    "SFX_LightningArc",
    "SFX_FrostShatter",
    "SFX_FireBurst",
    "SFX_SynergyTrigger",
)


def _f(val: float) -> dict:
    return {
        "struct": {"refPath": "/Script/Niagara.NiagaraFloat"},
        "value": {"value": float(val)},
    }


def _i(val: int) -> dict:
    return {
        "struct": {"refPath": "/Script/Niagara.NiagaraInt32"},
        "value": {"value": int(val)},
    }


def _c(r: float, g: float, b: float, a: float = 1.0) -> dict:
    return {
        "struct": {"refPath": "/Script/CoreUObject.LinearColor"},
        "value": {"r": float(r), "g": float(g), "b": float(b), "a": float(a)},
    }


def _v3(x: float, y: float, z: float) -> dict:
    return {
        "struct": {"refPath": "/Script/CoreUObject.Vector3f"},
        "value": {"x": float(x), "y": float(y), "z": float(z)},
    }


# Each system clones an existing verified UE 5.9 Duck burst template so materials,
# sprite renderers, curve bindings, and auto-destroy behavior stay 100% valid.
NIAGARA_SPECS = {
    "NS_FrostShatterBurst": {
        "template": "/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion",
        "edits": [
            # Crystalline ice shards
            ("CinnabarSparks", "EmitterUpdateScript", "EmitterState", ["Loop Duration"], _f(0.60)),
            ("CinnabarSparks", "EmitterUpdateScript", "SpawnBurst_Instantaneous", ["Spawn Count"], _i(52)),
            ("CinnabarSparks", "ParticleSpawnScript", "InitializeParticle", ["Color"], _c(0.22, 0.88, 1.0, 1.0)),
            ("CinnabarSparks", "ParticleSpawnScript", "InitializeParticle", ["Lifetime Min"], _f(0.22)),
            ("CinnabarSparks", "ParticleSpawnScript", "InitializeParticle", ["Lifetime Max"], _f(0.45)),
            ("CinnabarSparks", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size Min"], _f(3.5)),
            ("CinnabarSparks", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size Max"], _f(8.5)),
            ("CinnabarSparks", "ParticleSpawnScript", "AddVelocity", ["Velocity Speed"], _f(920.0)),
            ("CinnabarSparks", "ParticleUpdateScript", "GravityForce", ["Gravity"], _v3(0.0, 0.0, -650.0)),
            ("CinnabarSparks", "ParticleUpdateScript", "Drag", ["Drag"], _f(2.2)),
            # Crisp frosty vapor mist
            ("InkShockPlume", "EmitterUpdateScript", "EmitterState", ["Loop Duration"], _f(0.60)),
            ("InkShockPlume", "EmitterUpdateScript", "SpawnBurst_Instantaneous", ["Spawn Count"], _i(12)),
            ("InkShockPlume", "ParticleSpawnScript", "InitializeParticle", ["Color"], _c(0.45, 0.92, 1.0, 0.65)),
            ("InkShockPlume", "ParticleSpawnScript", "InitializeParticle", ["Lifetime Min"], _f(0.25)),
            ("InkShockPlume", "ParticleSpawnScript", "InitializeParticle", ["Lifetime Max"], _f(0.46)),
            ("InkShockPlume", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size Min"], _f(58.0)),
            ("InkShockPlume", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size Max"], _f(108.0)),
            ("InkShockPlume", "ParticleSpawnScript", "AddVelocity", ["Velocity Speed"], _f(280.0)),
            ("InkShockPlume", "ParticleUpdateScript", "GravityForce", ["Gravity"], _v3(0.0, 0.0, -40.0)),
            ("InkShockPlume", "ParticleUpdateScript", "Drag", ["Drag"], _f(4.2)),
            # Icy cyan-white crystalline shock ring
            ("EmberShockRing", "EmitterUpdateScript", "EmitterState", ["Loop Duration"], _f(0.60)),
            ("EmberShockRing", "ParticleSpawnScript", "InitializeParticle", ["Color"], _c(0.72, 0.96, 1.0, 1.0)),
            ("EmberShockRing", "ParticleSpawnScript", "InitializeParticle", ["Lifetime"], _f(0.24)),
            ("EmberShockRing", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size"], _f(210.0)),
        ],
    },
    "NS_FireNovaBurst": {
        "template": "/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst",
        "edits": [
            # Molten ember sparks
            ("BlastStreaks", "EmitterUpdateScript", "EmitterState", ["Loop Duration"], _f(0.65)),
            ("BlastStreaks", "EmitterUpdateScript", "SpawnBurst_Instantaneous", ["Spawn Count"], _i(48)),
            ("BlastStreaks", "ParticleSpawnScript", "InitializeParticle", ["Color"], _c(1.0, 0.42, 0.08, 1.0)),
            ("BlastStreaks", "ParticleSpawnScript", "InitializeParticle", ["Lifetime Min"], _f(0.26)),
            ("BlastStreaks", "ParticleSpawnScript", "InitializeParticle", ["Lifetime Max"], _f(0.52)),
            ("BlastStreaks", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size Min"], _f(4.0)),
            ("BlastStreaks", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size Max"], _f(8.5)),
            ("BlastStreaks", "ParticleSpawnScript", "AddVelocity", ["Velocity Speed"], _f(840.0)),
            ("BlastStreaks", "ParticleUpdateScript", "GravityForce", ["Gravity"], _v3(0.0, 0.0, -420.0)),
            ("BlastStreaks", "ParticleUpdateScript", "Drag", ["Drag"], _f(1.5)),
            # Fiery blast smoke
            ("VolcanicAsh", "EmitterUpdateScript", "EmitterState", ["Loop Duration"], _f(0.65)),
            ("VolcanicAsh", "EmitterUpdateScript", "SpawnBurst_Instantaneous", ["Spawn Count"], _i(16)),
            ("VolcanicAsh", "ParticleSpawnScript", "InitializeParticle", ["Color"], _c(0.32, 0.11, 0.03, 0.78)),
            ("VolcanicAsh", "ParticleSpawnScript", "InitializeParticle", ["Lifetime Min"], _f(0.30)),
            ("VolcanicAsh", "ParticleSpawnScript", "InitializeParticle", ["Lifetime Max"], _f(0.55)),
            ("VolcanicAsh", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size Min"], _f(78.0)),
            ("VolcanicAsh", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size Max"], _f(135.0)),
            ("VolcanicAsh", "ParticleSpawnScript", "AddVelocity", ["Velocity Speed"], _f(330.0)),
            ("VolcanicAsh", "ParticleUpdateScript", "GravityForce", ["Gravity"], _v3(0.0, 0.0, 180.0)),
            ("VolcanicAsh", "ParticleUpdateScript", "Drag", ["Drag"], _f(3.4)),
            # Blazing amber-gold nova ring
            ("ShockRing", "EmitterUpdateScript", "EmitterState", ["Loop Duration"], _f(0.65)),
            ("ShockRing", "ParticleSpawnScript", "InitializeParticle", ["Color"], _c(1.0, 0.64, 0.14, 1.0)),
            ("ShockRing", "ParticleSpawnScript", "InitializeParticle", ["Lifetime"], _f(0.28)),
            ("ShockRing", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size"], _f(255.0)),
        ],
    },
    "NS_LightningStrikeBurst": {
        "template": "/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion",
        "edits": [
            # High-contrast electric crackle sparks
            ("CinnabarSparks", "EmitterUpdateScript", "EmitterState", ["Loop Duration"], _f(0.50)),
            ("CinnabarSparks", "EmitterUpdateScript", "SpawnBurst_Instantaneous", ["Spawn Count"], _i(56)),
            ("CinnabarSparks", "ParticleSpawnScript", "InitializeParticle", ["Color"], _c(0.48, 0.72, 1.0, 1.0)),
            ("CinnabarSparks", "ParticleSpawnScript", "InitializeParticle", ["Lifetime Min"], _f(0.14)),
            ("CinnabarSparks", "ParticleSpawnScript", "InitializeParticle", ["Lifetime Max"], _f(0.35)),
            ("CinnabarSparks", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size Min"], _f(3.0)),
            ("CinnabarSparks", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size Max"], _f(7.5)),
            ("CinnabarSparks", "ParticleSpawnScript", "AddVelocity", ["Velocity Speed"], _f(1180.0)),
            ("CinnabarSparks", "ParticleUpdateScript", "GravityForce", ["Gravity"], _v3(0.0, 0.0, -180.0)),
            ("CinnabarSparks", "ParticleUpdateScript", "Drag", ["Drag"], _f(3.8)),
            # Ionized ozone flash plume
            ("InkShockPlume", "EmitterUpdateScript", "EmitterState", ["Loop Duration"], _f(0.50)),
            ("InkShockPlume", "EmitterUpdateScript", "SpawnBurst_Instantaneous", ["Spawn Count"], _i(10)),
            ("InkShockPlume", "ParticleSpawnScript", "InitializeParticle", ["Color"], _c(0.38, 0.52, 1.0, 0.62)),
            ("InkShockPlume", "ParticleSpawnScript", "InitializeParticle", ["Lifetime Min"], _f(0.16)),
            ("InkShockPlume", "ParticleSpawnScript", "InitializeParticle", ["Lifetime Max"], _f(0.34)),
            ("InkShockPlume", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size Min"], _f(54.0)),
            ("InkShockPlume", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size Max"], _f(96.0)),
            ("InkShockPlume", "ParticleSpawnScript", "AddVelocity", ["Velocity Speed"], _f(360.0)),
            ("InkShockPlume", "ParticleUpdateScript", "GravityForce", ["Gravity"], _v3(0.0, 0.0, 40.0)),
            ("InkShockPlume", "ParticleUpdateScript", "Drag", ["Drag"], _f(4.8)),
            # Snappy white-electric shockwave ring
            ("EmberShockRing", "EmitterUpdateScript", "EmitterState", ["Loop Duration"], _f(0.50)),
            ("EmberShockRing", "ParticleSpawnScript", "InitializeParticle", ["Color"], _c(0.76, 0.88, 1.0, 1.0)),
            ("EmberShockRing", "ParticleSpawnScript", "InitializeParticle", ["Lifetime"], _f(0.18)),
            ("EmberShockRing", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size"], _f(220.0)),
        ],
    },
    "NS_VoidImplosionBurst": {
        "template": "/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion",
        "edits": [
            # Arcane violet-magenta sparks
            ("CinnabarSparks", "EmitterUpdateScript", "EmitterState", ["Loop Duration"], _f(0.60)),
            ("CinnabarSparks", "EmitterUpdateScript", "SpawnBurst_Instantaneous", ["Spawn Count"], _i(46)),
            ("CinnabarSparks", "ParticleSpawnScript", "InitializeParticle", ["Color"], _c(0.72, 0.28, 1.0, 1.0)),
            ("CinnabarSparks", "ParticleSpawnScript", "InitializeParticle", ["Lifetime Min"], _f(0.22)),
            ("CinnabarSparks", "ParticleSpawnScript", "InitializeParticle", ["Lifetime Max"], _f(0.46)),
            ("CinnabarSparks", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size Min"], _f(4.0)),
            ("CinnabarSparks", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size Max"], _f(8.5)),
            ("CinnabarSparks", "ParticleSpawnScript", "AddVelocity", ["Velocity Speed"], _f(740.0)),
            ("CinnabarSparks", "ParticleUpdateScript", "GravityForce", ["Gravity"], _v3(0.0, 0.0, 80.0)),
            ("CinnabarSparks", "ParticleUpdateScript", "Drag", ["Drag"], _f(2.6)),
            # Deep void abyssal haze
            ("InkShockPlume", "EmitterUpdateScript", "EmitterState", ["Loop Duration"], _f(0.60)),
            ("InkShockPlume", "EmitterUpdateScript", "SpawnBurst_Instantaneous", ["Spawn Count"], _i(16)),
            ("InkShockPlume", "ParticleSpawnScript", "InitializeParticle", ["Color"], _c(0.14, 0.03, 0.24, 0.88)),
            ("InkShockPlume", "ParticleSpawnScript", "InitializeParticle", ["Lifetime Min"], _f(0.28)),
            ("InkShockPlume", "ParticleSpawnScript", "InitializeParticle", ["Lifetime Max"], _f(0.48)),
            ("InkShockPlume", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size Min"], _f(72.0)),
            ("InkShockPlume", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size Max"], _f(128.0)),
            ("InkShockPlume", "ParticleSpawnScript", "AddVelocity", ["Velocity Speed"], _f(240.0)),
            ("InkShockPlume", "ParticleUpdateScript", "GravityForce", ["Gravity"], _v3(0.0, 0.0, 60.0)),
            ("InkShockPlume", "ParticleUpdateScript", "Drag", ["Drag"], _f(3.5)),
            # Luminous violet-magenta detonation ring
            ("EmberShockRing", "EmitterUpdateScript", "EmitterState", ["Loop Duration"], _f(0.60)),
            ("EmberShockRing", "ParticleSpawnScript", "InitializeParticle", ["Color"], _c(0.92, 0.36, 1.0, 1.0)),
            ("EmberShockRing", "ParticleSpawnScript", "InitializeParticle", ["Lifetime"], _f(0.26)),
            ("EmberShockRing", "ParticleSpawnScript", "InitializeParticle", ["Uniform Sprite Size"], _f(230.0)),
        ],
    },
}


def _ensure_not_in_pie():
    les = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    if les.is_in_play_in_editor():
        raise RuntimeError("PIE is running! Stop PIE before importing or saving assets.")


def _project_root() -> Path:
    return Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))


def import_vfx_meshes() -> dict:
    """Import SM_VfxCrescentWave and SM_VfxArcanePrism, assign stylized materials, disable collision."""
    _ensure_not_in_pie()
    src_dir = _project_root() / "AssetsStaging" / "Meshes"
    folder = "/Game/Duck/Meshes"
    smes = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    manager = ue.InterchangeManager.get_interchange_manager_scripted()
    report = {}

    for mesh_name, spec in MESH_SPECS.items():
        glb_path = src_dir / f"{mesh_name}.glb"
        if not glb_path.is_file():
            raise FileNotFoundError(f"Missing GLB: {glb_path}")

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
        soft_path = ue.SoftObjectPath()
        soft_path.import_text(pipeline.get_path_name())
        params.override_pipelines = [soft_path]

        source = manager.create_source_data(str(glb_path))
        imported = manager.import_asset(folder, source, params)
        meshes = [obj for obj in imported if isinstance(obj, ue.StaticMesh)]
        if len(meshes) != 1:
            raise RuntimeError(f"Expected 1 StaticMesh for {mesh_name}, got {imported}")
        mesh = meshes[0]
        expected_obj_path = f"{folder}/{mesh_name}.{mesh_name}"
        if mesh.get_path_name() != expected_obj_path:
            raise RuntimeError(f"Unexpected asset path {mesh.get_path_name()} != {expected_obj_path}")

        # Verify slots and assign stylized default materials
        slots = []
        for idx, smat in enumerate(mesh.static_materials):
            slot_name = str(smat.get_editor_property("imported_material_slot_name"))
            slots.append(slot_name)
            mat_path = spec["slot_materials"].get(slot_name, "/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive")
            mat = ue.EditorAssetLibrary.load_asset(mat_path)
            if not mat:
                raise RuntimeError(f"Failed to load material {mat_path}")
            mesh.set_material(idx, mat)

        if tuple(slots) != spec["expected_slots"]:
            raise RuntimeError(f"{mesh_name} slot mismatch: got {slots}, expected {spec['expected_slots']}")

        # Disable all collision on VFX meshes so they never block pawns or camera
        smes.remove_collisions(mesh)
        num_lods = int(smes.get_lod_count(mesh))
        for lod_idx in range(num_lods):
            for sec_idx in range(len(slots)):
                try:
                    smes.enable_section_collision(mesh, False, lod_idx, sec_idx)
                except Exception:
                    pass

        bs = mesh.get_editor_property("body_setup")
        if bs:
            try:
                di = bs.get_editor_property("default_instance")
                di.set_editor_property("collision_profile_name", "NoCollision")
                di.set_editor_property("collision_enabled", ue.CollisionEnabled.NO_COLLISION)
            except Exception:
                pass

        if not ue.EditorAssetLibrary.save_loaded_asset(mesh, False):
            raise RuntimeError(f"Failed to save {expected_obj_path}")

        box = mesh.get_bounding_box()
        size = box.max - box.min
        report[mesh_name] = {
            "path": expected_obj_path,
            "size_cm": [round(float(size.x), 2), round(float(size.y), 2), round(float(size.z), 2)],
            "slots": [
                {
                    "name": str(s.get_editor_property("imported_material_slot_name")),
                    "material": s.material_interface.get_path_name() if s.material_interface else None,
                }
                for s in mesh.static_materials
            ],
            "simple_collisions": int(smes.get_simple_collision_count(mesh)),
            "convex_collisions": int(smes.get_convex_collision_count(mesh)),
            "lod0_section_collisions": [
                bool(smes.is_section_collision_enabled(mesh, 0, i)) for i in range(len(slots))
            ],
        }
    return report


def import_combat_sfx() -> dict:
    """Import the 5 synergy combat SFX .wav files into /Game/Duck/Audio/ as SoundWaves."""
    _ensure_not_in_pie()
    src_dir = _project_root() / "AssetsStaging" / "Audio"
    dest_folder = "/Game/Duck/Audio"
    tasks = []

    for name in SFX_NAMES:
        wav = src_dir / f"{name}.wav"
        if not wav.is_file():
            raise FileNotFoundError(f"Missing WAV: {wav}")
        task = ue.AssetImportTask()
        task.filename = str(wav)
        task.destination_path = dest_folder
        task.destination_name = name
        task.replace_existing = True
        task.automated = True
        task.save = False
        tasks.append(task)

    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

    report = {}
    for name in SFX_NAMES:
        asset_path = f"{dest_folder}/{name}"
        sw = ue.EditorAssetLibrary.load_asset(asset_path)
        if not sw or not isinstance(sw, ue.SoundWave):
            raise RuntimeError(f"Failed to import SoundWave: {asset_path}")
        sw.set_editor_property("looping", False)
        try:
            sw.set_editor_property("sound_group", ue.SoundGroup.SOUNDGROUP_EFFECTS)
        except Exception:
            pass
        if not ue.EditorAssetLibrary.save_loaded_asset(sw, False):
            raise RuntimeError(f"Failed to save SoundWave: {asset_path}")
        report[name] = {
            "path": sw.get_path_name(),
            "duration_s": round(float(sw.get_editor_property("duration")), 3),
            "looping": bool(sw.get_editor_property("looping")),
        }
    return report


async def build_niagara_bursts(call_tool) -> dict:
    """Create/refresh the 4 elemental Niagara burst systems via NiagaraToolset_System."""
    _ensure_not_in_pie()
    dest_folder = "/Game/Duck/VFX"
    report = {}

    for sys_name, spec in NIAGARA_SPECS.items():
        asset_path = f"{dest_folder}/{sys_name}"
        ref_path = f"{asset_path}.{sys_name}"

        if ue.EditorAssetLibrary.does_asset_exist(asset_path):
            ue.EditorAssetLibrary.delete_asset(asset_path)
            await asyncio.sleep(0)

        await call_tool(
            "NiagaraToolsets.NiagaraToolset_System.CreateNiagaraSystem",
            assetName=sys_name,
            assetPath=dest_folder,
            templateSystem={"refPath": spec["template"]},
        )
        await asyncio.sleep(0)

        for emitter_name, script_name, module_name, input_stack, input_data in spec["edits"]:
            await call_tool(
                "NiagaraToolsets.NiagaraToolset_System.SetStackInputData",
                stackInputRef={
                    "system": {"refPath": ref_path},
                    "emitterName": emitter_name,
                    "scriptName": script_name,
                    "moduleName": module_name,
                    "inputNameStack": input_stack,
                },
                inputData=input_data,
            )

        await asyncio.sleep(0)
        compile_state = await call_tool(
            "NiagaraToolsets.NiagaraToolset_System.GetSystemCompileState",
            system={"refPath": ref_path},
        )
        issues = await call_tool(
            "NiagaraToolsets.NiagaraToolset_System.GetStackIssues",
            system={"refPath": ref_path},
        )

        ns = ue.EditorAssetLibrary.load_asset(asset_path)
        if not ns:
            raise RuntimeError(f"Failed to load {asset_path}")
        if not ue.EditorAssetLibrary.save_loaded_asset(ns, False):
            raise RuntimeError(f"Failed to save {asset_path}")

        report[sys_name] = {
            "path": ns.get_path_name(),
            "template": spec["template"],
            "aggregateStatus": compile_state.get("aggregateStatus"),
            "bHasErrors": compile_state.get("bHasErrors"),
            "bHasWarnings": compile_state.get("bHasWarnings"),
            "stackIssues": issues,
        }
    return report


async def run_all(call_tool) -> dict:
    """Run all synergy asset imports and Niagara builds, then save dirty packages."""
    meshes = import_vfx_meshes()
    await asyncio.sleep(0)
    sfx = import_combat_sfx()
    await asyncio.sleep(0)
    niagara = await build_niagara_bursts(call_tool)
    await asyncio.sleep(0)
    return {"meshes": meshes, "audio": sfx, "niagara": niagara}
