# Build recipe (Blender side, in order)

Each step is one short script through `execute_blender_code`. Save a new numbered `.blend` first. Log one line per phase to a text datablock with fake user. Skip phases the model does not need (a prop has no interior or rig).

1. **Phase 0.** Scene units (cm, Unit Scale 0.01). Collections as needed, for example: exterior, interior, rig, colliders, sockets.
2. **Smoke test.** Box body, one long arm on one side, one hinge bone, a 1 m cube, a crate with two `UCX_` hulls, one shape key. Export, run `scripts/fbx_inspect.py --check`, import, check axes, root scale, bones, convex count, morph names. Repeat for any new export setting. Expected results: `sources.md` experiment log.
3. **Main body.** For long hard-surface bodies: cross-section rings lofted along X (the front axis), 14+ vertices per ring, flat shading. Cap ends with a center vertex and triangle fan. Run `bmesh.ops.recalc_face_normals`; `bm.calc_volume(signed=True)` must be positive.
4. **Appendages.** Limbs, wings, handles, wheels: lofted rings or primitives. Build both sides from a side sign, never a negative-scale mirror. Object origin = bone head (hinge parts) or joint.
5. **Openings** (windows, doors, vents). `inset_region`, then move the vertices of the original face list. Doors are separate slab objects in the recess. Glass is a separate object of quads about 4 mm in front of the recessed faces.
6. **Interior** (only for enterable models). Floor, walls, ceiling per zone; partitions with doorways; furniture as boxes. `bmesh.ops.remove_doubles`, triangulate at the end.
7. **Collision.** Boxes where possible, `bmesh.ops.convex_hull` for tapered pieces. Leave door openings open.
8. **Materials.** One palette PNG (cells per color), a few materials sharing it, one UV map, one cell per face group.
9. **Rig.** Armature, rigid weights, optional damage or variant meshes.
10. **Actions.** One per clip. Then run `scripts/validate_blender.py`, export, check the file with `fbx_inspect.py --check`, re-import into a scratch scene, and read back scale, bone count, bounding box.

Track a triangle budget per phase and report it.
