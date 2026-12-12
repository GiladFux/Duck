# Rigging, skeletal meshes and animation

Load for: armatures, bone naming, extra or missing bones, `root1`, root scale, skinning, animation export/import, root motion, retargeting, morph targets, physics assets.

## How an armature crosses FBX

Bones export as `LimbNode`; the armature **object** as a Null (`armature_nodetype='NULL'`, default; Blender advises Null "unless you experience issues") [R16][R17] [DOC]. Unreal's result depends on the object name [R04][R13] [EXP, legacy import]:

| Armature object name | Bones in file | Unreal skeleton |
|---|---|---|
| `Armature` | `root > spine > head` | `[root, spine, head]` (object dropped) |
| `root` | `root > spine > head` | `[root, root1, spine, head]` |
| `Rig` | same | `[Rig, root, spine, head]` (object becomes root bone) |
| `root` | `spine > head` (no bone `root`) | `[root, spine, head]` (Layout B, problem-log #2) |

Only the exact name `Armature` is dropped [R13]; the behaviour was reported back to UE 4.16 [R158] [COM]. Interchange naming behaviour untested [UNV].

**Two valid layouts:**
- **Layout A (characters, root motion):** object `Armature`, first bone `root` at the origin pointing +Y, roll 0. Gives a real `root` bone to animate [R13][R90].
- **Layout B (rigid / mechanical rigs whose root never moves):** object `root`, no bone named `root`. The object becomes the root bone; root motion would mean animating the object, which the community advises against [R15][R163] [COM].

Check before export: `python -I scripts/fbx_inspect.py file.fbx --check` prints the predicted Unreal bone list.

## Bone axes, leaf bones, deform-only

- Primary/Secondary Bone Axis default Y/X; any other pair adds a correction matrix. Leave Y/X [R16][R17].
- `add_leaf_bones` operator default is **True** (confirmed live in 5.2.2 [R192]); it appends `<bone>_end` to childless bones. Always pass `False` [R16][R14].
- `use_armature_deform_only` (default False) drops non-deforming bones unless they have deforming children [R16]. On for Rigify-style rigs [INF].
- Apply Transform (`bake_space_transform`) is "known to be broken with armatures/animations"; keep it off [R16].
- Physics-root bones (vehicles, ragdoll root bodies): point **+Y, roll 0** so the bone has no `Lcl Rotation` in the FBX (problem-log #27).

## Root scale 100

It enters the file two ways [R09][R14]: `UnitScaleFactor 100` (ALL/UNITS at Unit 1.0) or `Lcl Scaling 100` on the armature node (default NONE at Unit 1.0). Sizes can still look right. Sockets and physics then sit 100x out (problem-log #3). Fix: cm authoring (Unit 0.01). `fbx_inspect.py --check` catches both cases. The Unreal-side ref-pose scale could not be read through MCP [R09] [UNV]; check the Skeleton Tree root Bone Transform in the editor.

## Skin weights

Unreal default skinning: 4 or 8 influences by platform; Unlimited Bone Influences (Project Settings > Engine > Rendering > Skinning, restart) caps at 12, threshold 8 recommended; mobile 75 bones per section [R89] [DOC]. Limit Total and Normalize All in Blender to the project limit [INF]. Interchange glTF reportedly keeps 4 [R169] [COM]. Dual quaternion skinning: no documented path [UNV]. Rigid parts: one vertex group per mesh, same name as the bone, weight 1.0.

## Animation export

Exporter defaults: `bake_anim=True`, `bake_anim_use_all_bones=True`, `bake_anim_use_nla_strips=True`, `bake_anim_use_all_actions=True`, `bake_anim_force_startend_keying=True`, step 1.0, simplify 1.0 [R16][R26][R192].
- **Mesh export:** `bake_anim=False`, otherwise stray actions still write AnimStacks [R26][INF].
- **Single clip:** `object_types={'ARMATURE'}`, `bake_anim=True`, All Actions **off**, NLA **off** (exports the active action), Force Start/End on, simplify 0 [R16][R163].
- **Many clips:** one FBX per action (most robust) or All Actions on, NLA off: each action becomes an AnimStack, with an action slot validated per object (Blender 4.4+ slotted actions) [R17][R52].
- Blender 4.4+/5.x: read keys from `action.layers[].strips[].channelbags[].fcurves`, not `action.fcurves` [R52][R56].
- Bake constraints and IK to deform bones (Bake Animation samples the evaluated pose) [INF].

## Animation import

- Animation-only import needs an existing Skeleton; animations are shareable only across meshes on the same Skeleton [R62][R61] [DOC].
- Options: Animation Length, Use Default Sample Rate, Custom Sample Rate, Import Bone Track, Preserve Local Transform, Override Animation Name [R59].
- Measured: 10 keys at 24 fps -> `sequenceLength 0.375`, 10 sampled keys, 24 fps kept [R11] [EXP]. Expect length = (keys-1)/fps.
- MCP `SkeletalMeshTools.import_file(import_animations=True)` imports animation together with a mesh. **Animation-only FBX failed through MCP** ("produced no assets"); use the editor dialog with Skeleton set, Import Mesh off (problem-log #9).
- Editor clip names: `<File>_Animsroot_<Action>`; rename (problem-log #8).

## Root motion

Translation on the root **bone**, Enable Root Motion on the sequence or montage, an Anim Blueprint Root Motion Mode (No Extraction / Ignore / From Everything / From Montages Only), Root Lock (Ref Pose / Anim First Frame / Zero), Force Root Lock [R90] [DOC]. Walking and Falling ignore root-motion Z [R90]. Animate the root bone, not the armature object [R163] [COM].

## Retargeting and reference pose

IK Rig + IK Retargeter handle different bone counts, names and orientations through chains, Set Pelvis, Retarget Pose editing (A/T pose) and Auto Align [R91] [DOC]. Import options Use T0 As Ref Pose and Update Skeleton Reference Pose change the bind pose; keep both off unless needed [R59]. Interchange users report the bind pose taken from frame 0 [R155] [COM]; a 5.7.1 crash with T0 + morph targets [R185] [COM].

## Morph targets

- Unreal imports blend shapes as morph targets named after the shape key when Import Morph Targets is on [R63][R59] [DOC].
- Through MCP default import the FBX contained `BlendShape` but `get_morph_target_names` returned `[]` [R11] [EXP]. The tool exposes no morph option: import morph assets in the editor dialog or with `scripts/ue_import.py` (`import_morph_targets=True`).
- Apply every non-Armature modifier first (see `meshes.md`). Nanite has no morph targets [R80].

## Physics asset

Create Physics Asset on first import gives spheres with a capsule root, joints free on rotation, locked on position [R59][R92]. Shapes are stored in bone-local space: re-fit them after any change of a bone's rest orientation, and reimport the animations (problem-log #27, import checklist step 4).

## Character procedure

1. Scene Metric, Unit 0.01, cm. Character 180 BU, feet at Z 0, **facing +X**, at the world origin [R09][R10].
2. Mesh: apply rotation and scale; apply non-Armature modifiers on morph meshes; Merge by Distance, Recalculate Outside; one UV map; materials `M_<Name>`, no `.001`.
3. Armature Layout A; bone names exact (no `.L`, `.001`, spaces); apply armature rotation/scale **before** animating.
4. Weights: Armature modifier pointing at the armature; Limit Total 4 or 8; Normalize All.
5. Actions: one per clip, fake user; animate `root` for root motion.
6. Export mesh+skeleton: `scripts/export_fbx_template.py` KIND `skeletal`. Export clips: KIND `anim`.
7. `python -I scripts/fbx_inspect.py SK_Hero.fbx --check`: UnitScaleFactor 1, no node scale, predicted bones start `root`, no `root1`, no `_end`.
8. Import: Skeletal; Skeleton none on first import; Create Physics Asset on; Use T0 As Ref Pose off; Import Morph Targets as needed; Convert Scene on; Force Front XAxis **off**.
9. Verify: `get_bone_names` (root first, count = Blender deform bones), `get_bounds` (extent z about 90, origin z about 90), `get_morph_target_names`, clip length; play a clip and check direction.

## Troubleshooting

| Symptom | Cause | Fix | Refs |
|---|---|---|---|
| Rotated 90 deg about Z | Built facing -Y (arrives +Y), or Force Front toggled | Build facing +X, Force Front off everywhere | R10 R59 |
| Facing backward | Built facing -X, or Y flipped twice | Rebuild facing +X; remove manual mirror | R02 |
| Lying down / rotated about X | Forward/Up changed with Convert Scene off; Apply Transform on | Defaults -Z/Y, Use Space Transform on, Apply Transform off | R16 R18 |
| Scale 100 / 0.01 | See coordinates-units.md | Unit 0.01, cm authoring | R09 |
| Spikes, stretched skin | Unnormalised or >4/8 influences; group names not matching bones; unapplied scale | Normalize, Limit Total, apply before binding | R89 R29 |
| Wrong rest pose | Use T0 As Ref Pose; transforms applied after animating | T0 off; apply before rigging; reimport | R59 R29 |
| Missing bones | Non-deform bones dropped by Only Deform | Mark deform, or deform children | R16 |
| Extra bones | Object not named `Armature`; `root1`; `_end` leaf bones | Layout A/B; `add_leaf_bones=False` | R04 R13 R16 |
| Animation offset / sliding | Object animated instead of root bone; Root Lock; rest pose differs between mesh and anim FBX | Animate root bone; same skeleton and settings | R90 R163 |
| Root motion missing/doubled | Enable Root Motion off; AnimBP mode; motion on pelvis | Enable per clip, set mode | R90 |
| Retarget/orientation mismatch | Changed bone axes; A vs T pose | Leave Y/X; Retarget Pose, Auto Align | R91 R16 |
| Physics bodies sideways after rest change | Bodies in bone-local space | Re-fit physics asset | R15 |
| No morph targets | Import Morph Targets off (MCP tool); non-Armature modifier dropped keys | Editor dialog or `ue_import.py`; apply modifiers first | R11 R17 |
