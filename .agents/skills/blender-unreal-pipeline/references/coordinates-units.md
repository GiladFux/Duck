# Coordinates, transforms, units and scale

Load for: wrong size, wrong facing, 90-degree errors, pivots, sockets, root scale, rotations of placed actors. Tags and IDs: see `sources.md`.

## The whole bridge in two facts

1. **One Y flip.** Default exporter axes (Forward `-Z`, Up `Y`, Use Space Transform on) plus Unreal Convert Scene give Blender `(x, y, z)` -> Unreal `(x, -y, z)` [R02][R10] [EXP]. The exporter writes the axis frame into the file header and the importer undoes it, so changing Forward/Up or `bake_space_transform` did not change the result [R02] [EXP]. Do not add a manual flip or pre-rotation: only one handedness conversion may exist [INF].
2. **One factor of 100.** 1 Unreal unit = 1 cm [R68] [DOC]. Where the exporter puts the 100 depends on Unit Scale and Apply Scalings (table below). The MCP/legacy import **ignores `UnitScaleFactor`** [R09] [EXP].

Unreal: Z up, left-handed, +X forward, +Y right [R67] [DOC]. Blender: Z up, right-handed; front view looks along +Y, so model fronts face -Y [R28] [DOC].

## Facing

- Blender +X -> Unreal +X. Blender +Y -> Unreal -Y [R10] [EXP].
- A character built facing Blender -Y (front view) arrives facing **Unreal +Y**, not +X [R10] [EXP]. A vendor guide's claim that it arrives +X [R162] is contradicted for Force Front XAxis off [R14].
- Rule: **build facing Blender +X, right side on Blender -Y, Force Front XAxis off**. Force Front on is derived as `(-y, -x, z)` and untested [INF]. Never mix both settings in one project: assets end up 90 deg apart [INF].

## Units: the exporter formulas [R17][R18] [DOC, source]

`U = 100 * scene.unit_settings.scale_length` when Apply Unit (`apply_unit_scale`) is on, **fixed 100 when it is off**. `gs` = exporter Scale (`global_scale`).

| `apply_scale_options` | Root node `Lcl Scaling` | File `UnitScaleFactor` | Size after MCP/legacy default import |
|---|---|---|---|
| `FBX_SCALE_NONE` (All Local, default) | U*gs | 1 | correct |
| `FBX_SCALE_UNITS` | gs | U | **100x small at U=100** |
| `FBX_SCALE_CUSTOM` | U | gs | correct only if gs = 1 |
| `FBX_SCALE_ALL` | 1 | U*gs | **100x small at U=100** |

Measured [R09] [EXP]: at Unit 1.0, NONE wrote `UnitScaleFactor 1` and `Lcl Scaling [100,100,100]` on the armature and mesh nodes (size right, armature carries scale 100); ALL and UNITS wrote `UnitScaleFactor 100` and no node scale (1.8 cm instead of 180). At **Unit 0.01 every option wrote `UnitScaleFactor 1` and no node scale**. Vertex data is always in Blender units. The editor dialog in the original project honoured the factor (sizes right, root scale 100), which fits Convert Scene Unit applying there and not in the scripted path; the dialog state was never recorded [R14][R15] [INF]. Epic documents Convert Scene Unit but not its default [R59] [DOC].

**Rules** [EXP+INF]:
1. Project standard: Metric, **Unit Scale 0.01, Length Centimeters**, Apply Unit on, Scale 1.0. Model a 1.8 m character as 180 BU.
2. Prefer `FBX_SCALE_ALL` at 0.01 in scripts: same file as NONE at 0.01, but a forgotten Unit Scale fails loudly (100x small) instead of silently (node scale 100 on the armature).
3. Never turn Apply Unit off at Unit 0.01: U stays 100, everything 100x too big.
4. Exactly one stage owns the factor. Do not combine exporter Scale, Import Uniform Scale and Convert Scene Unit.
5. Do not change Unit Scale mid-project. If you must, rescale everything (problem-log #10, #16).
6. Static meshes from an old metre scene: Unit 1.0 + `FBX_SCALE_NONE` also gives the right size [R01]. Do not use it for armatures.

## Conversion table

| Setup | 1 m cube | 10 cm cube | 1.8 m character | 10 m wall | Status |
|---|---|---|---|---|---|
| Recommended: Unit 0.01, modelled 100/10/180/1000 BU | 100 uu | 10 | 180 | 1000 | mechanism [EXP] R09, values [INF] |
| Unit 1.0 metres, NONE | 100 | 10 | 180 (armature node scale 100) | 1000 | [EXP] R01 R09 |
| Unit 1.0 metres, ALL or UNITS, MCP/legacy default | 1 | 0.1 | 1.8 | 10 | [EXP] R01 R09 |
| same, importer honours the factor | 100 | 10 | 180 | 1000 | [UNV] |
| Unit 0.01 but modelled in metres | 1 | 0.1 | 1.8 | 10 | [EXP] R09 for 1.8 |
| Unit 0.01, Apply Unit off | 10,000 | 1,000 | 18,000 | 100,000 | [INF] from source |
| Unit 1.0 with cm typed in (100 BU cube) | 10,000 | 1,000 | 18,000 | 100,000 | [INF] |

## Transforms and pivots

- **Static mesh import bakes object location, rotation and scale into the vertices. The asset pivot is the Blender world origin**, not the object origin [R02][R12] [EXP]. A 2 m box Rz +90 at (1,2,0) m arrived unrotated with bounds (75,-300,-25)..(125,-100,25) [R12]. Epic: "The pivot point is always located at the origin (0,0,0) when exporting" [R60] [DOC].
- So: put each asset at the world origin with the pivot you want at (0,0,0) before export. For kits, a corner on the grid [R60].
- Unapplied scale is baked too (2.0 -> 200 cm, no actor scale) [R01] [EXP]. Still apply rotation and scale (Ctrl+A) so mesh data, bones and sockets agree, and before binding or animating a rig [R29] [DOC]. Apply does not touch pose locations, curves or constraints [R29].
- Skeletal mesh pivot = root bone [R61] [DOC]. The exporter applies the global axis/unit matrix only at root nodes, so conversion errors show up as the root node's `Lcl Rotation` / `Lcl Scaling` [R18][R09]. The pair `Lcl Rotation [-90,0,0]` on the armature node and `[90,0,0]` on the first bone is the normal axis frame, not an error [R09].
- Negative scale mirrors winding. Apply it (Blender flips normals when applying a negative scale) or, better, build both sides as real geometry [R29][R34] [DOC].
- Unreal options Transform Vertex to Absolute / Bake Pivot in Vertex (Interchange `bake_meshes`, `bake_pivot_meshes`) change baking; defaults undocumented, set them explicitly [R59][R84].

## Rotations (scene import, sockets, cameras)

Blender exports Euler XYZ [R18]. Unreal `TRotator`: yaw, then pitch, then roll; yaw left-handed, pitch and roll right-handed [R71] [DOC]. Derived single-axis mapping [INF]:

| Blender | Unreal |
|---|---|
| Rx = c | Roll = +c |
| Ry = b | Pitch = -b |
| Rz = a | Yaw = -a |

Example [INF]: a placed object at Blender (200, -50, 100) cm with Rz +90 -> Unreal location (200, 50, 100), Yaw -90. Verify on one actor before trusting a scene import.

Usual causes of a 90-degree error, in order [INF]: Forward/Up changed with Convert Scene off; Force Front XAxis toggled between assets; bone axes changed from Y/X [R16]; unapplied rotation; a physics-root bone pointing +X (problem-log #27).

## Precision

Large World Coordinates: default WORLD_MAX about 88 million km [R69] [DOC]. float32 spacing at 10 km from the origin is about 1 mm [INF]. Keep geometry near its own origin and place it in Unreal.

## Troubleshooting flow

```
Measure Blender Dimensions (with Unit Scale) vs Unreal bounds
├─ 0.01x  -> fbx_inspect: UnitScaleFactor 100? -> ALL/UNITS at Unit 1.0. Fix: Unit 0.01 + cm authoring
│          -> UnitScaleFactor 1? -> metres typed in a 0.01 scene, or Import Uniform Scale 0.01
├─ 100x   -> Apply Unit off? exporter Scale != 1? Import Uniform Scale != 1? cm typed at Unit 1.0?
├─ 1x     -> skeletal? fbx_inspect --check: Lcl Scaling 100 on Armature/mesh -> Unit 1.0 + NONE. Re-author in cm
└─ orientation
   ├─ faces +Y         -> built facing -Y. Rotate to +X, apply rotation
   ├─ lying down       -> Convert Scene off / Forward-Up changed / rotation applied twice
   ├─ 90 deg between assets -> Force Front XAxis differs
   ├─ physics sideways -> body bone points +X (problem-log #27)
   └─ mirrored         -> extra negative scale or manual Y flip
```
