# Exporter and importer settings, and per-asset procedures

Load for: exact export or import settings, UI path to Python name mapping, step lists for a given asset type.

Baseline for every procedure: **Unit Scale 0.01, cm authoring, facing +X, rotation and scale applied, asset at the world origin**. Blender UI path: **File > Export > FBX (.fbx)**, then the option label. Python names verified against the operator signature [R26] and live RNA in Blender 5.2.2 [R192].

## Blender exporter

| UI label | Python kwarg | Static | Skeletal | Animation | Default |
|---|---|---|---|---|---|
| Selected Objects / Active Collection | `use_selection` / `use_active_collection` / `collection` | selection or `collection="SM_X"` | same | same | False (whole scene) |
| Object Types | `object_types` | `{'MESH'}` (+`'EMPTY'` for `SOCKET_`) | `{'ARMATURE','MESH'}` | `{'ARMATURE'}` | all |
| Scale | `global_scale` | 1.0 | 1.0 | 1.0 | 1.0 |
| Apply Unit | `apply_unit_scale` | True | True | True | True |
| Apply Scalings | `apply_scale_options` | `'FBX_SCALE_ALL'` | `'FBX_SCALE_ALL'` | `'FBX_SCALE_ALL'` | `'FBX_SCALE_NONE'` |
| Forward / Up | `axis_forward` / `axis_up` | `'-Z'` / `'Y'` | same | same | same |
| Use Space Transform | `use_space_transform` | True | True | True | True |
| Apply Transform | `bake_space_transform` | False | **False** | False | False |
| Apply Modifiers | `use_mesh_modifiers` | True | True (non-Armature pre-applied) | n/a | True |
| Smoothing | `mesh_smooth_type` | `'FACE'` | `'FACE'` | n/a | `'OFF'` |
| Triangulate Faces | `use_triangles` | False (use modifier) | False | n/a | False |
| Tangent Space | `use_tspace` | False | False | n/a | False |
| Vertex Colors | `colors_type` | `'SRGB'` or `'NONE'` | same | n/a | `'SRGB'` |
| Add Leaf Bones | `add_leaf_bones` | False | **False** | **False** | **True** |
| Primary / Secondary Bone Axis | `primary_bone_axis` / `secondary_bone_axis` | n/a | `'Y'` / `'X'` | same | Y / X |
| Only Deform Bones | `use_armature_deform_only` | n/a | True | True | False |
| Armature FBXNode Type | `armature_nodetype` | n/a | `'NULL'` | `'NULL'` | `'NULL'` |
| Baked Animation | `bake_anim` | **False** | **False** | True | **True** |
| Key All Bones / NLA / All Actions | `bake_anim_use_all_bones` / `bake_anim_use_nla_strips` / `bake_anim_use_all_actions` | n/a | n/a | True / False / per clip plan | True / True / True |
| Force Start/End, Sampling, Simplify | `bake_anim_force_startend_keying` / `bake_anim_step` / `bake_anim_simplify_factor` | n/a | n/a | True / 1.0 / 0.0 | True / 1.0 / 1.0 |
| Path Mode / Embed | `path_mode` / `embed_textures` | `'COPY'` / False, or `'STRIP'` | same | n/a | `'AUTO'` / False |

`scripts/export_fbx_template.py` applies this table (KIND `static`, `skeletal`, `anim`).

## Unreal importer

| Legacy dialog option | Legacy Python (`FbxImportUI` + `*_import_data`) | Interchange equivalent | Baseline |
|---|---|---|---|
| Convert Scene | `convert_scene` | translator / `CoordinateSystemPolicy` [R151] (mapping unverified) | on |
| Force Front XAxis | `force_front_x_axis` | `bForceFrontXAxis` | **off** |
| Convert Scene Unit | `convert_scene_unit` | `bConvertSceneUnit` | either (file factor is 1) |
| Import Uniform Scale | `import_uniform_scale` | `import_offset_uniform_scale` | 1.0 |
| Combine Meshes | `combine_meshes` | `combine_static_meshes` | off (MCP tool default **on**) |
| Auto Generate Collision | `auto_generate_collision` | `collision` + `fallback_collision_type` | off if UCX provided |
| One Convex Hull Per UCX | `one_convex_hull_per_ucx` | same | on |
| Normal Import Method | `normal_import_method = FBXNIM_IMPORT_NORMALS` | `recompute_normals=False` | import normals |
| Normal Generation | `normal_generation_method = MIKK_T_SPACE` | `use_mikk_t_space`, `recompute_tangents` | MikkTSpace |
| Remove Degenerates | `remove_degenerates` | same | on |
| Generate Lightmap UVs | `generate_lightmap_u_vs` | same | off under Lumen/Nanite |
| Build Nanite | `build_nanite` | same | per asset |
| Import Mesh LODs | `import_mesh_lods` | `import_lods` (needs `bake_meshes`) | off |
| Import Materials / Textures | `import_materials` / `import_textures` | material / texture pipeline | first import only |
| Reorder Material to FBX Order | `reorder_material_to_fbx_order` | none documented | off |
| Skeleton | `skeleton` | `common_skeletal_meshes_and_animations_properties.skeleton` | none (new) or the mesh's own |
| Import Morph Targets | `import_morph_targets` | same | as needed |
| Use T0 As Ref Pose / Update Skeleton Ref Pose | `use_t0_as_ref_pose` / `update_skeleton_reference_pose` | same | off / off |
| Create Physics Asset | `create_physics_asset` | same | on, first import |
| Import Animations | `import_animations` | animation pipeline / `import_only_animations` | per type |

Sources [R59][R86][R132][R133][R134][R135][R74][R84][R85][R138][R73][R94] [DOC]. `scripts/ue_import.py` sets these from editor Python.

**MCP `import_file` tools** [R192]: only `import_materials` (default False), `import_textures` (False), `combine_meshes` (static, default **True**), `import_animations`, `create_physics_asset`, `skeleton` (skeletal). Everything else is the legacy default, and Convert Scene Unit is not applied [R09]. They refuse existing asset names [R07].

## Procedures

Each lists only deltas from the baseline. See topic files for the why.

**1. Static prop** (crate, 100 cm). Collection `SM_Crate` with object `SM_Crate`, materials `M_Crate_*`. Pivot at base centre or grid corner, at world origin. Cleanup, Smooth by Angle or sharp edges, temporary Triangulate last. UV0. `UCX_SM_Crate_00` convex. Export KIND static. Import with materials on first time, Build Nanite if dense. Verify: extent (50,50,50) for a centred cube; triangles = Blender; convex count 1; slot names = Blender materials [R05][R01]. Fails: pivot offset (object not at origin) [R12], 100x [R09], hull visible (name mismatch).

**2. Modular kit.** `SM_Kit_Wall_400x300_A`; **one FBX per piece** (first-mesh-only collision; Combine loses pivots) [R60]. 50/100 cm modules, origin on a corner, cm increment snapping [R60][R70]. Hard edges at module borders. Trim sheet / tiling UV0, few shared materials. Box-like UCX per segment, openings open. Build Nanite with matching Position Precision across the kit [R81]; lightmap UVs only for baked lighting [R111]. Verify bounds equal module sizes; snap two pieces at the 10/50 grid with no gap. Fails: Nanite cracks, light leaks at seams.

**3. Complex hard-surface** (many parts). Moving parts as separate statics in a Blueprint, or a rigid skeletal [INF]. Each static part exported with its hinge at the world origin (pivot = origin) [R12]. Apply booleans/bevels; triangulate before baking [R60][R32]. Bevel (Harden Normals) + Weighted Normal; FACE; import normals; **Interchange: untick Recompute Normals** [R33][R156]. Bake wear, ORM, master MI. Several UCX hulls. Nanite for dense parts; Explicit Tangents if faceting [R81]. Exact-tangent bakes: `use_tspace=True` + Import Normals and Tangents.

**4. Skeletal character.** See `rigging-animation.md` procedure. `SK_Hero`, Layout A, 180 BU, facing +X. Export KIND skeletal. Import with no Skeleton (creates `SK_Hero_Skeleton`), Create Physics Asset, T0 off. Verify bones, bounds, morphs. MCP `SkeletalMeshTools.import_file` works for a cm FBX (`UnitScaleFactor` 1, no node scale) [R04][R14]; morphs need the editor dialog or `ue_import.py`.

**5. One animation clip.** Action active on the armature, fake user; scene fps = target, or rely on the file rate (24 kept) [R11]. Root motion on `root` bone. Export KIND anim with All Actions **off**, NLA off. Import: Skeleton = the character's own (required), Import Mesh off; editor dialog or `ue_import.py` (MCP fails on animation-only FBX, problem-log #9). Verify length = (keys-1)/fps, play for direction, root-motion displacement.

**6. Skeletal mesh with many clips.** Option A: one FBX per action (most robust) [R163]. Option B: mesh FBX + one anim FBX with All Actions on, NLA off; each action becomes an AnimStack [R17]. Epic's docs conflict on many takes per file: count clips after import [R61][R62]. Rename `<File>_Anims<root>_<Action>` to `AS_Hero_<Action>` [R150].

**7. Collision mesh.** Hulls `UCX_SM_Rock_00..NN`, closed, convex, no materials, same world space [R60][R05]. One render mesh per FBX. Import: Auto Generate Collision off, One Convex Hull Per UCX on; Interchange Collision on + According to Mesh Name [R74]. Verify convex count = hull count; render bounds exclude hulls. `UBX_` only through the editor dialog (MCP drops it).

**8. Morph / facial asset.** Shape keys `Basis` + named targets (`JawOpen`, `BlinkL`); apply every non-Armature modifier [R17][R11]. Export KIND skeletal (with `bake_anim=True` if shape-key values are animated). Import Morph Targets on (not via MCP tool); not Nanite [R80]. Verify `get_morph_target_names` lists every key [R142]. Static mesh with morphs on Interchange: `convert_statics_with_morph_targets_to_skeletals` [R94].

**9. Scene with many objects.** Default: export each unique mesh at the origin (procedure 1), rebuild placement in Unreal with ISMs / Level Instances [INF]. Scene route: FBX Scene Import / Interchange Import Into Level / USD Stage [R66][R75][R124]; transforms keep Y negated and Yaw = -Rz. FBX loses instancing [R28]. Lights/cameras for placement only.

**10. Texture-heavy PBR asset.** `T_X_BC` (sRGB), `T_X_N` (Non-Color, tangent), `T_X_ORM` (Non-Color), `T_X_E` (sRGB), power-of-two [R42][R108]. Pick one green-channel flip. Export Path Mode COPY, or STRIP and import textures separately. Unreal: BC Default + sRGB, N Normalmap, ORM Masks (sRGB off); master MI with texture parameters [R107][R109]. Alternative: glTF/GLB for PBR fidelity [R36]. Verify flags and look under manual exposure.
