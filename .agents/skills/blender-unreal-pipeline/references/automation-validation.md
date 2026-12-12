# Automation, validation, reimport and pipeline

Load for: batch export, scripted import, reimport, catching silent regressions, naming, folders, source control, MCP vs scripts.

## Which tool for which job

| Layer | Use for | Entry points |
|---|---|---|
| Blender MCP `execute_blender_code` | Interactive build, inspect, validate, export | `scripts/validate_blender.py`, `scripts/export_fbx_template.py` (set `result` to a dict) |
| Blender headless | Same scripts in batch or CI | `blender -b file.blend --python x.py --python-exit-code 1 -- args` [R50]; operator context via `Context.temp_override` [R55] |
| Blender Collection Exporters (4.2+) | Per-collection export saved in the .blend | Collection properties > Exporters; `Collection.exporters`, `bpy.ops.collection.export_all()`; FBX handler idname unverified [R51][R57][R14] |
| FBX gate | Prove units, node scale, bone list before Unreal | `python -I scripts/fbx_inspect.py file.fbx --check` (exit 1 on error) |
| Unreal MCP | Default-option import, numeric verification, materials, sockets, collision generation | Tools below |
| Unreal editor Python | Import with explicit options, replace in place, snapshots | `scripts/ue_import.py` (`AssetImportTask` + `FbxImportUI`) [R130][R132]; Interchange: `InterchangeManager.import_asset/reimport_asset` [R136][R137] |
| Unreal commandlet | Headless batch | `UnrealEditor-Cmd.exe Proj.uproject -run=pythonscript -script="x.py"` (loads no level) or `-ExecutePythonScript=` [R149] |
| Data Validation | Asset rules on save and in CI | `EditorValidatorBase` (`k2_can_validate_asset`, `k2_validate_loaded_asset`), `EditorValidatorSubsystem.add_validator`, `-run=DataValidation` [R146][R147][R148] |

MCP agents are for exploration and verification. Keep repeatable steps as scripts in the repo [INF].

## Unreal MCP tools used by this skill [R192]

Toolset prefix `editor_toolset.toolsets.`. Arguments take `{"refPath": "/Game/Path/Asset.Asset"}`.
- `static_mesh.StaticMeshTools`: `import_file(folder_path, asset_name, source_file, import_materials=False, import_textures=False, combine_meshes=True)`, `get_bounds`, `get_vertex_count`, `get_triangle_count`, `get_lod_count`, `get_material_slots`, `get_material`, `set_material`, `is_nanite_enabled`, `set_nanite_enabled`, `generate_convex_collisions`, `remove_collisions`, `generate_lods`, `get_lod_thresholds`, `set_lod_thresholds`.
- `skeletal_mesh.SkeletalMeshTools`: `import_file(..., skeleton=None, import_materials=False, import_textures=False, import_animations=False, create_physics_asset=False)`, `get_bone_names`, `get_bone_parent`, `get_bone_children`, `get_bounds`, `get_vertex_count`, `get_section_count`, `get_lod_count`, `get_material_slots`, `get_morph_target_names`, `get_skeleton`, `get_physics_asset`, `assign_physics_asset`, `add_socket`, `get_socket_names`, `get_socket_transform`, `set_socket_transform`.
- `object.ObjectTools.get_properties(instance, properties)`: collision via `<mesh>:BodySetup_0`, `aggGeom`; animation via `sequenceLength`, `numberOfSampledKeys`, `skeleton`.
- `EditorToolset.LogsToolset.GetLogEntries(category="", pattern="FactoryCreateFile|LogInterchange", maxEntries=20)`: which importer ran, import warnings.
- `EditorToolset.EditorAppToolset.SearchCVars`: e.g. `Interchange.FeatureFlags.Import.FBX`.
- `ProgrammaticToolset.execute_tool_script`: loop many tool calls (imports limited to re, math, json, time, datetime, copy).
- Limits measured [R07][R08][R09][R11]: no import options beyond the listed ones, no editor Python, no in-place reimport (existing name: "already exists"), no ref-pose bone transforms, morph targets not imported, animation-only FBX fails.

## Verification recipe (MCP, no human)

1. Blender: `validate_blender.py` -> no errors.
2. Export; `fbx_inspect.py --check` -> `RESULT OK`, predicted bones as intended.
3. Import into a scratch folder first when settings are new.
4. `GetLogEntries` -> importer and warnings (`No smoothing group`, tangents, degenerates).
5. Static: `get_bounds` vs Blender cm dimensions; `get_triangle_count` vs Blender triangles; `get_material_slots` = Blender material names; `aggGeom` convex count = UCX count.
6. Skeletal: `get_bone_names` (root first, no `root1`, no `_end`, count = deform bones); `get_bounds`; `get_morph_target_names`; animation `sequenceLength` = (keys-1)/fps.
7. Say which checks were by number and which by eye. Bounds cannot prove root scale 1; only the FBX gate or the editor Skeleton Tree can [R09][R15].

Measured example (this skill's own test, UE 5.8.3, MCP defaults) [R192]: 100 cm crate + `UCX_SM_SkillCrate_00` (90 cm) + `_01` (20 cm at x 60) at Unit 0.01 -> bounds +-50, 2 convex elements (second at x 50..70); Layout A rig 180 cm -> `[root, spine, head]`, extent z 90, origin z 90.

## Reimport and stability

- **Reimport in place** (right-click Reimport, `InterchangeManager.reimport_asset`, or `AssetImportTask` with `replace_existing`). Never delete and re-import: it reset a material to `WorldGridMaterial` [R07] [EXP] and breaks references.
- Materials are matched on reimport by the imported slot name from the FBX material name [R64][R141] [DOC]. Treat Blender material names as an API: no `.001`, no renames, append new slots at the end.
- `import_materials` / `import_textures` on the first import only; then assign master MIs.
- Interchange remembers the pipeline stack and options, and removed the preserve-or-replace material choice; `reimport_strategy`: `APPLY_NO_PROPERTIES`, `APPLY_PIPELINE_PROPERTIES`, `APPLY_EDITOR_CHANGED_PROPERTIES` [R75][R138] [DOC].
- Rest orientation changed: re-fit physics asset shapes (bone-local) and reimport the animations [R15].
- Moving the source folder breaks reimport (`get_first_filename()` is absolute); re-point with `scripted_add_filename` [R144].
- Custom LODs: `StaticMeshEditorSubsystem.reimport_all_custom_lods` [R139].
- Write each export to a **new** folder until the import checks out (SKILL.md export checklist).

## Snapshot diff

`ue_import.snapshot_static` / `snapshot_skeletal` + `diff`: LOD count, triangles, UV channels, slot names, convex/simple collision counts, bounds, morphs, sockets [R139][R140][R142] [DOC names; thresholds INF]. Fail on slot name/order change, extent change above 0.5%, or unexpected counts. Over MCP, the same numbers come from the tools above; store them as JSON next to the export.

## Naming and folders

- Epic prefixes: `SM_`, `SK_`, `SKEL_`, `T_`, `M_`, `MI_`, `PHYS_`, `AS_`, `AM_`, `BS_`, `ABP_`, `BP_`; pattern `[Prefix]_[AssetName]_[Descriptor]_[Variant]` [R150] [DOC]. Allar's guide differs (`S_`, `A_`, texture suffixes); do not mix [R172] [COM].
- Collision `UCX_<Mesh>_NN`; sockets `SOCKET_<Mesh>_NN` (single mesh) [R60].
- `.blend` is the source of truth, kept outside `Content/`, numbered saves (`Model_v00.blend`, ...) [R15].
- One manifest per asset (blend, collection, kind, FBX path, Unreal destination, skeleton); optional metadata tags `export_hash`, `source_blend` via `EditorAssetLibrary.set_metadata_tag` [R145] [INF].
- Source control: Git LFS for `*.uasset *.umap *.blend *.fbx` with locking, or Perforce [R176] [COM].

## Interchange transition

One wrapper per importer, so switching is a one-file change [INF]. When moving to Interchange, snapshot-diff every asset and expect instances instead of materials, recomputed normals unless disabled, socket/material-count parity gaps (UE-243553) [R168][R156][R157] [COM]. Duplicate and edit the default pipeline (Recompute Normals off, parent material = your master) once per project [R155][R156].

## Pipeline for a solo developer or small team [INF]

1. Asset.blend, one collection per asset, cm, +X facing, names per convention.
2. `validate_blender.py` (exit 1 on errors).
3. Export with explicit kwargs to a new folder (`export_fbx_template.py` or a collection loop).
4. `fbx_inspect.py --check`.
5. Snapshot before (if the asset exists).
6. Import / reimport (MCP for defaults that suffice, `ue_import.py` otherwise); materials off after the first import.
7. Snapshot after + diff; fail -> keep the old export folder.
8. Data Validation (naming, UV, collision, slot rules).
9. Commit .blend + .fbx + .uasset with locks.
