---
name: blender-unreal-pipeline
description: Use when building, rigging, exporting or checking a model in Blender through the Blender MCP and importing or verifying it in Unreal Engine through the Unreal MCP, or when answering Blender to Unreal questions. Covers unit scale, axis mapping and facing, transforms and pivots, armature and root-bone rules, skinning, animation and root motion, morph targets, collision (UCX), materials and PBR conversion, textures, normal maps, UVs and lightmaps, lighting and cameras, FBX/glTF/USD choice, Interchange vs legacy importer, import and reimport steps, sockets, validation scripts, verification without a human, and a problem log of known failures. Trigger on Blender to Unreal, FBX export, skeletal mesh import, root bone scale 100, root1 duplicate bone, socket offsets, 100x too small or large, model rotated 90 degrees, missing collision, white or shiny material after import, inverted normal map, or any Blender MCP / Unreal MCP model task.
---

# Blender to Unreal pipeline

Read this before you build, export or import a model. Follow the rules in order. Load only the reference files the task needs (routing table below). When you find a new problem, add it to `references/problem-log.md` before you finish.

## Routing

| Task | Load |
|---|---|
| Static prop, kit piece, hard-surface | `references/meshes.md`, `coordinates-units.md`, `settings-reference.md` (procedures 1-3), `collision-physics.md` if it needs collision |
| Character, rig, animation, morphs | `references/rigging-animation.md`, `coordinates-units.md`, `settings-reference.md` (procedures 4-6, 8) |
| Collision or physics problem | `references/collision-physics.md` |
| Material, texture, normal map, UV, lightmap, "looks wrong" | `references/materials-textures.md`, `settings-reference.md` (procedure 10) |
| Lights, cameras, whole scene, look mismatch | `references/lighting-cameras-scene.md` |
| Which format, which importer, Unreal to Blender | `references/formats-roundtrip.md` |
| Batch export, scripted import, reimport, CI, naming | `references/automation-validation.md` |
| Import came in wrong | `references/troubleshooting.md` first, then the file it names; `problem-log.md` for past cases |
| Exact exporter / importer option, UI label to Python name | `references/settings-reference.md` |
| Source, evidence level or experiment behind a claim | `references/sources.md` |

Citations `[Rnn]` resolve in `references/sources.md`. Tags: [EXP] measured (Blender 5.2.2 + UE 5.8.3, legacy importer via MCP), [DOC] official, [COM] community, [INF] inference, [UNV] unverified. Say which level an answer rests on.

## Answering a question

1. Identify the asset type and the intended result.
2. Establish the Blender and Unreal versions (`bpy.app.version_string`; Unreal `SearchCVars` or the editor title). Behaviour differs between UE 5.3-5.8 and Blender 4.x-5.x; the references flag known differences.
3. Ask only for what you cannot read yourself.
4. Inspect with MCP when available: scene units, transforms, modifiers, bones, the FBX file, the imported asset.
5. Use the references; check official docs for anything marked [UNV] or version-specific before relying on it.
6. Give exact steps and settings, say why each matters, and say which conversions are automatic and which are manual. Never stack two conversions for the same thing.
7. Verify by numbers where possible, and cite sources.

## Setup check (do first)

1. Blender MCP: the Blender add-on must be running and connected. Test with a cheap read call (`get_objects_summary`). Tools: `execute_blender_code`, `get_objects_summary`, `get_screenshot_of_area_as_image`, `get_screenshot_of_window_as_image`. Tool names here match one common Blender MCP; if yours differ, map them by purpose.
2. Unreal MCP: editor must be open with the MCP plugin on (often `http://127.0.0.1:8000/mcp`; use your configured address). Test with `list_toolsets`. Toolset names below (`StaticMeshTools`, `PhysicsAssetToolset`, ...) come from that plugin; map them by purpose if yours differ. Full tool list: `references/automation-validation.md`.
3. Save a new numbered `.blend` (`Model_v00.blend`, `v01`, ...) before any change. Never overwrite an old one.
4. Run the smoke test (below) before the real model if any export setting is new.

## Hard rules

**Units.** Author in centimeters: Unit System Metric, Unit Scale 0.01, Length Centimeters. 1 Blender unit = 1 cm. A meter-authored scene puts a factor 100 into the FBX in one of two places: `UnitScaleFactor` 100 (`FBX_SCALE_ALL` / `FBX_SCALE_UNITS`) or, with the exporter default `FBX_SCALE_NONE`, `Lcl Scaling 100` on the armature and mesh nodes. Unreal then gives the `root` bone scale 100 and sockets sit 100x too far out, or (MCP import, which ignores `UnitScaleFactor`) the mesh arrives 100x too small [R09]. The mesh can look right, which hides the bug. At Unit Scale 0.01 every option writes `UnitScaleFactor` 1 and no node scale. Check with `python -I scripts/fbx_inspect.py file.fbx --check`: it must print `RESULT OK`. Details: `references/coordinates-units.md`.

**Axes.** Exporter defaults: Forward `-Z`, Up `Y`, space transform on, `bake_space_transform` off. Result: Blender X is Unreal X. Blender Y is **minus** Unreal Y [R02][R10]. So put the model's front on Blender **+X** and the right side on Blender **-Y**; a model facing Blender -Y arrives facing Unreal +Y. Keep Force Front XAxis off. Verify sides by bone or socket name (`Arm_L` on Unreal -Y), not by viewport direction.

**Pivots.** Static mesh import bakes object location, rotation and scale into the vertices; the asset pivot is the Blender **world origin** [R12]. Put each asset at the origin with its pivot point at (0,0,0).

**Armature.**
- Only an armature **object** named exactly `Armature` is dropped on import; any other object name becomes the root bone [R13]. Two layouts work:
  - Layout B (rigid and mechanical rigs): name the object `root` and add no bone named `root`, or Unreal makes `root1`.
  - Layout A (characters, root motion): object `Armature`, first bone `root`, so there is a real root bone to animate.
- Bone names exact and case-sensitive. No `.L`, `.001`, spaces.
- `add_leaf_bones=False`, or `_end` bones appear (the operator default is True).
- Rigid skinning: one vertex group per mesh, same name as the bone, weight 1.0, no auto weights, nothing on `root`.
- Hinge parts: object origin = bone head, bone tail along the hinge line.
- Left and right hinge bones must point the **same** way. Opposite bones make one angle move the two surfaces in opposite directions.
- Apply scale and rotation. No negative scale. Build both sides as real geometry.
- **Vehicles (Chaos `WheeledVehiclePawn`): the bone that carries the physics root body must have an identity rest frame.** Chaos takes forward = local X and suspension = local -Z from that body. In Blender, point that bone **+Y with roll 0**, or put the body on `root`. If the bone points +X, its local Y is forward and Chaos drives the vehicle sideways: the tyre side grip blocks forward rolling (problem 27). Check: `fbx_inspect.py` shows no `Lcl Rotation` on the body bone.

**Meshes.** Triangulate with a temporary modifier for export only. Flat shading unless asked; export `mesh_smooth_type='FACE'`. One UV map. Collision as `UBX_<Mesh>_NN` (box) and `UCX_<Mesh>_NN` (convex) in the same FBX, `<Mesh>` = the render object's exact name. Shape keys survive only if every non-Armature modifier is applied first [R17][R11].

**Materials.** FBX carries only base colour and normal textures into Unreal; roughness, metallic, emissive and all shading models are lost [R06]. Rebuild materials in Unreal as a master material plus instances, assigned by slot name. Blender material names become slot names: keep them stable, no `.001`. Details: `references/materials-textures.md`.

**Animations.** One action per clip, fake user on. Hinge motion (doors, lids, flaps, jaws) = rotation about bone local Y. Blender 5.x: read `action.layers[].strips[].channelbags[].fcurves`, not `action.fcurves`. Unreal names clips `<File>_Animsroot_<Action>`; rename after import.

## Validate before export

Run `scripts/validate_blender.py` through `execute_blender_code` (set `COLLECTION`) or headless. It is read-only and reports `error` / `warning` / `recommendation`: unit scale, unapplied or negative scale, rotation, objects off the origin, missing UVs, empty slots, `.001` materials, missing texture files, degenerate faces, loose vertices, non-manifold edges, shape keys with modifiers, armature naming and `root1`, multiple root bones, collision names without a render mesh. Fix errors; judge warnings (an unapplied rotation or an open mesh can be intended).

## Export checklist

1. Numbered save. 2. Scene is cm and the model reads the right length. 3. Objects visible (hidden ones are skipped by selection export). 4. Scale 1, rotation 0, asset at the world origin. 5. Armature rules above. 6. Armature modifier points at the exported armature object. 7. Add Triangulate, export, remove it. 8. Settings: `use_selection`, `global_scale=1.0`, `apply_unit_scale=True`, `apply_scale_options='FBX_SCALE_ALL'`, `axis_forward='-Z'`, `axis_up='Y'`, `use_space_transform=True`, `bake_space_transform=False`, `mesh_smooth_type='FACE'`, `add_leaf_bones=False`, `primary_bone_axis='Y'`, `secondary_bone_axis='X'`, `use_armature_deform_only=True`, `bake_anim=False` for meshes. 9. Animations FBX: armature only, bake on, force start/end keys, NLA strips off, all actions off for a single clip (on for one take per action). 10. Run `fbx_inspect.py --check`. 11. Write to a **new** folder; do not overwrite the one Unreal imported from until the import checks out.

See `scripts/export_fbx_template.py` (KIND `skeletal`, `static`, `anim`) for a ready export call, and `references/settings-reference.md` for every option.

## Import checklist (Unreal)

1. **Which importer runs.** The MCP `import_file` tools use the legacy `FbxFactory` with default options; they ignore `UnitScaleFactor` and expose only `import_materials` (default off), `import_textures`, `combine_meshes` (static, default on), `import_animations`, `create_physics_asset`, `skeleton` [R08][R09]. The editor dialog in UE 5.5+ uses Interchange (material instances; Recompute Normals on by default, which discards custom normals) [R155][R156]. Confirm with `LogsToolset.GetLogEntries` (pattern `FactoryCreateFile|LogInterchange`).
   - **MCP import is fine for cm FBX** (`fbx_inspect --check` OK): static meshes with `StaticMeshTools.import_file`, skeletal meshes with `SkeletalMeshTools.import_file` [R04]. It also works when the editor dialog says "nothing to import ... chosen pipeline options" (problem 25). Check size by `get_bounds` / `get_triangle_count` against Blender. Name all collision pieces `UCX_` (the MCP import drops `UBX_`) and assign materials by hand. In a copied level, reset the old actor's `animationData.animToPlay` after swapping a skeletal mesh (problem 26).
   - **Not through MCP:** an FBX with `UnitScaleFactor` other than 1 (arrives scaled wrong, problem 4), animation-only FBX (problem 9), morph targets (the tool imports none [R11]), and reimport over an existing asset (refused [R07]). Use the editor dialog or `scripts/ue_import.py` in editor Python.
2. Re-import over the existing asset (right-click, **Reimport**) to keep skeleton, physics asset, materials, references. Do not delete and re-import.
3. Animation FBX: Skeleton = the mesh's own skeleton, Import Animations on, Import Mesh off. Never point at another skeleton.
4. After a reimport that changed a bone's rest orientation, re-set that bone's physics asset shapes (`PhysicsAssetToolset.SetCapsule` / `SetBox`), because they are stored in bone-local space. Also reimport the animation FBX, because clips store a track for every bone.
5. Verify with read-only MCP calls: bone names (count, `root` first, no `root1`, no `_end`), bounds, morph target names, material slot names, animation `sequenceLength` / `numberOfSampledKeys` / `skeleton`, collision `aggGeom` element counts. Recipe: `references/automation-validation.md`.
6. Hinge test: open short 2-key test clips for each hinged part, scrub, and check the direction of motion from a fixed view. Say which checks were by number and which by eye.

**Glass.** Never rely on the Blender shader: Glass BSDF does not export to FBX and opacity is often dropped. Keep glass as its own mesh and material slot. In Unreal use a master material (Translucent, Two Sided, `Opacity` and `Roughness` parameters) and assign an instance of it to the glass slot, so a reimport cannot reset the FBX-generated parent. If windows still look solid, check geometry behind the glass first (problem 18). See problem 21.

**Sockets.** Create with `add_socket` / `set_socket_transform`, all on `root`. Tools cannot read bone orientations, so do not use bone-relative offsets. With root scale 1 and no rotation, socket location = mesh-space cm. If sockets are 100x out, fix the export, never divide the values.

## Smoke test (cheap, catches the big bugs)

A box body, one long arm on one side only, one hinge bone, a 1 m cube, a crate with two `UCX_` hulls, one shape key. Export, import, check: front direction, which side the long arm is on, cube = 100 cm, root scale 1 (`fbx_inspect --check`), bone list, convex count 2, morph names. This found the axis, `root1` and unit-scale bugs. Expected numbers: `references/sources.md` experiment log.

## Blender MCP habits

- `execute_blender_code` must set `result` to a **dict**.
- Read `o.type` / `o.data` before `bpy.data.objects.remove(o)`.
- Prefer data API and bmesh. Set mode and active object before operators.
- For tests, build in a new scene (`bpy.data.scenes.new`), switch back and remove it afterwards; do not save or reload the user's file.
- `get_screenshot_of_area_as_image` needs `area_ui_type='VIEW_3D'`. "Front" view shows a +X-facing model from the side.
- `bmesh.ops.inset_region` returns the **rim** faces. To recess a window or door, move vertices of the original face list.
- Cut windows and doors with inset/extrude, not booleans. Pre-build rings with extra vertices at sill, window top, door edges.
- Log each phase to a text datablock (`PIPELINE_LOG`), one line per phase.
- If the MCP socket (9876) is down, run `blender.exe --background file.blend --python script.py`, print `RESULT`+JSON, and render checks with the Workbench engine. Generate whole models from numbered stage scripts (for example body, parts, interior, rig, export) so any dimension can be changed and rebuilt. If the model has an outer shell and an interior, derive shell, inner walls, glass and floor from one shared profile function so the interior always fits (problem 22).

## Unreal MCP habits

- `get_properties` takes `instance` and `properties`.
- `ProgrammaticToolset.execute_tool_script` loops many calls in one request (allowed imports: re, math, json, time, datetime, copy).
- `CaptureEditorImage` returns a large base64 string saved to a file; decode with Python, then read the PNG.
- Package paths are case-sensitive in the registry. Use the case the registry returns.
- Never run a Blender export and an Unreal import on the same file path at once.
- Import experiments into a scratch folder (for example `/Game/_PipelineResearch/`); do not save or touch production assets without permission.

## Verification without a human

- Hinge direction: set the action, `frame_set`, read the evaluated mesh, compare a vertex on the moving edge against rest pose.
- Root scale: only `fbx_inspect.py --check` (UnitScaleFactor and node `Lcl Scaling`) or the editor Details panel proves it. Bounds do not.
- Never present a screenshot as proof of rotation sign or root scale.

## Deeper reference

- `references/problem-log.md`: symptom, cause, fix, status for every known problem. Append new ones.
- `references/build-recipe.md`: ordered Blender build phases that worked.
- Topic references: see Routing. `references/sources.md` holds the evidence and the experiment log.
- Installed as a plugin, the same steps exist as commands: `/blender-unreal-pipeline:validate`, `:check-fbx`, `:export`, `:verify-import`, `:smoke-test`, `:diagnose`.
