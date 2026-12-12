# Collision and physics

Load for: missing or wrong collision, collision imported as visible geometry, UCX naming, physics simulation, traces, character movement, debug.

Visible geometry is not collision. Treat collision as its own asset: authored in Blender as named hulls, or generated in Unreal, then verified by count.

## Simple vs complex

Simple collision = primitives and convex hulls in the BodySetup; complex = the triangle mesh. Collision Complexity [R95] [DOC]:
- Project Default / Simple And Complex: simple for movement and physics, complex for complex traces.
- Use Simple As Complex: no trimesh; saves memory.
- Use Complex As Simple: trimesh answers simple queries too, but "you cannot simulate the object".

Measured project: default `CTF_UseSimpleAndComplex`, imported meshes `CTF_UseDefault` [R08] [EXP].

## What transfers from Blender

Only named collision meshes. Blender rigid-body settings are not part of the FBX collision pipeline; mass, damping, CCD, physical materials are set per body in Unreal [R97] [DOC, INF for non-transfer].

Prefixes [R60] [DOC]: `UBX_` box (undeformed rectangular prism), `UCP_` capsule, `USP_` sphere, `UCX_` convex, each followed by `<RenderMeshName>_##`.
- Name must match the render mesh **FBX object name** exactly; the Unreal asset name does not matter [R05] [EXP].
- Collision must be in the same FBX. With several meshes with custom collision in one file, only the first mesh's collision imports (legacy) [R60].
- Box and sphere fail on non-uniformly scaled meshes; spheres serve rigid bodies and zero-extent traces only [R60].
- Concave UCX gets split unpredictably; keep hulls convex, with small gaps between them [R60].
- Hull offsets are kept literally in cm: build hulls in the same world space as the render mesh, scale applied [R05] [EXP].
- Measured: 2 UCX objects -> 2 convex elements, 0 box elements, not render geometry [R05] [EXP]. The MCP import drops `UBX_` (0 box elements), so name every piece `UCX_` when importing through MCP (problem-log #25).
- Interchange: Collision option (Import Collision / Import Collision According to Mesh Name / One Convex Hull Per UCX) and `fallback_collision_type` [R74][R85] [DOC]. A 5.5.4 bug left "Collision Generated" false [R166] [COM]. Removing UCX from an FBX may not clear old collision on reimport [R180] [COM].

Blender side: hulls from `bmesh.ops.convex_hull` or Convex Hull operator, closed, no materials, in a `colliders` collection, exported with the render mesh. `scripts/validate_blender.py` checks that every `UCX_` name has a render mesh.

## Unreal-side generation

Static Mesh Editor: Sphere, Capsule, Box, 10/18/26-DOP, Auto Convex (Hull Count, Max Hull Verts, Hull Precision) [R96]. MCP: `StaticMeshTools.generate_convex_collisions(mesh, hull_count=4, max_hull_verts=16, hull_precision=100000)` replaces existing collision; `remove_collisions` removes all [R192].

## Bodies, channels, queries

- Collision Enabled: No Collision / Query Only / Physics Only / Collision Enabled. Presets such as BlockAll, Pawn, CharacterMesh, PhysicsActor, Ragdoll [R98] [DOC].
- Overlap events need Generate Overlap Events on both; hit events need Simulation Generates Hit Events [R99].
- Mass in kg, Mass Scale, damping, Center Of Mass Offset, Use CCD per body [R97].
- Skeletal meshes do not use UCX: they use a Physics Asset; characters move with their capsule (Pawn) [R92][R98].
- Walkable floor angle "around 45 degrees" [R101] [DOC]. Capsule 34/88, 44.765 deg, 45 cm step height are commonly cited but unverified [R186] [UNV]; the Python API documents `max_step_height` and `walkable_floor_angle` without defaults [R153]. Read them from your project's character.

## Debug

- `show COLLISION` and `stat game` [R100] [DOC]; Static Mesh Editor Show > Collision.
- Chaos debug draw `p.Chaos.DebugDraw.Enabled 1`, `p.Chaos.Solver.DebugDrawShapes 1` (from an issue report) [R167] [COM].
- By number over MCP: `get_properties` on `<mesh>:BodySetup_0`, property `aggGeom`, compare `convexElems` / `boxElems` counts (problem-log #14).

## Worked examples

| Asset | Blender | Unreal | Why |
|---|---|---|---|
| Wall 400x20x300 cm with a door | One box-shaped `UCX_SM_Wall_00..02` per solid segment (left, right, lintel); opening left open | BlockAll; Project Default complexity | Boxes are cheapest; doorways need custom collision [R60][R15] |
| Complex prop (chair) | 3-6 non-intersecting UCX hulls with small gaps | One Convex Hull Per UCX on; PhysicsActor if simulated | Auto-split of concave hulls is unpredictable; simulation needs simple collision [R60][R95] |
| Static vehicle body | Few UCX hulls for pawn blocking | Simple And Complex, or Complex As Simple (never simulates) | Static, so complex-as-simple is allowed [R95] |
| Skeletal character | No UCX; clean bones | Physics Asset on import; CharacterMesh on mesh, Pawn on capsule; re-fit after rest changes | Movement uses the capsule; hits use Physics Asset bodies [R92][R98] |
| Projectile-accurate target | Accurate render mesh; simple hulls for movement | Simple And Complex; traces with Trace Complex; skeletal targets: tighten Physics Asset bodies | Skeletal traces hit Physics Asset bodies (forum) [R95][R188] |
| Enterable building interior | UCX/UBX walls with openings; visual interior separate | Visual interior actor NoCollision; only collision mesh collides | Avoid capsule stuck in complex visual collision (problem-log #19) |

## Collision checklist

1. Render mesh at the world origin, scale applied.
2. Hulls `UCX_<RenderObjectName>_NN`, closed, convex, same world space, no materials.
3. One render mesh with collision per FBX.
4. Import: Auto Generate Collision off when UCX present; One Convex Hull Per UCX on.
5. Verify: convex count = UCX count, render bounds exclude hulls, `show COLLISION` in PIE.
