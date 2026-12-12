# Meshes, normals, LODs and Nanite

Load for: shading artifacts, smoothing warnings, triangulation, vertex counts, modifiers, shape keys on export, LODs, Nanite, static vs skeletal choice.

## Triangulation

- Unreal renders triangles only. Epic: "always best to manually triangulate the mesh in the 3D application" [R60] [DOC].
- The importer triangulated quads itself (`Triangulating static mesh <name>` in the log). A non-planar quad: 2 tris / 4 verts; pre-triangulated in Blender: 6 verts [R03] [EXP]. Which diagonal Unreal picks is unknown [UNV].
- Two different Blender defaults: exporter `use_triangles` uses Beauty/Beauty; the Triangulate modifier's Python default is `quad_method='SHORTEST_DIAGONAL'` [R17][R32] [DOC]. Use **one** method for the normal-map bake and the export. With custom normals use the modifier's `keep_custom_normals` (Fixed quad method works best) [R32] [DOC]; both properties exist in 5.2.2 [R192].
- Pattern: add a temporary Triangulate modifier last, export, remove it (see `scripts/export_fbx_template.py`).

## Normals and smoothing

- Blender 4.1+ removed Auto Smooth: sharpness is the `sharp_edge` / `sharp_face` attributes, Smooth by Angle is a modifier or operator [R31][R34] [DOC].
- The exporter always writes normals; it writes a smoothing layer only for Smoothing = Face/Edge/Smoothing Groups [R17] [DOC]. Default `mesh_smooth_type='OFF'` [R192] logs Unreal's `No smoothing group information was found in this FBX scene`; FACE and EDGE do not. The geometry was identical in all three modes (64 render verts), so on the legacy path the warning is cosmetic [R03] [EXP].
- **Interchange recomputes normals by default** ("ignores and recomputes normals"), discarding custom and weighted normals, unless you untick Recompute Normals or edit the pipeline [R156] [COM, Epic staff, 5.5.x; 5.8 default unread].
- Legacy dialog: Normal Import Method = Compute / Import Normals / Import Normals and Tangents; Normal Generation Method = MikkTSpace / Built-in [R59][R152] [DOC]. Post-import: Build Settings `recompute_normals`, `recompute_tangents`, `use_mikk_t_space` [R87].
- **Recommendation** [INF]: export `mesh_smooth_type='FACE'`; import normals (legacy Import Normals, Interchange Recompute Normals off); tangents recomputed with MikkTSpace.

## Tangents

MikkTSpace is the shared standard [R58]. Blender `use_tspace` works only on tri/quad meshes [R26]. Exact tangent bakes: `use_tspace=True` + Import Normals and Tangents [R59]. Nanite derives tangents in the pixel shader unless **Explicit Tangents** is on (~10% more storage); faceting only on Nanite meshes points there [R80][R81][R88] [DOC].

## Modifiers and shape keys

- `use_mesh_modifiers` (default True) exports the evaluated mesh with **viewport** settings [R26] [DOC]. A Subdivision hidden in the viewport exports low-poly [INF].
- Tooltip says Apply Modifiers "prevents exporting shape keys". Precise rule from source: shape keys are lost only when a **non-Armature** modifier forces evaluation; an Armature-only mesh keeps its `BlendShape` with the option on or off [R17][R11][R14] [DOC+EXP]. So apply every non-Armature modifier on morph meshes first.
- Stack order for props [INF]: geometry (Mirror, Array, Bevel, Subdivision), shading (Weighted Normal or Smooth by Angle), Triangulate last. Weighted Normal: Face Area / Corner Angle / Face Area and Angle, Keep Sharp, Face Influence [R33].

## Hygiene Unreal will not fix

Remove Degenerates "should be enabled" [R59]. Clean in Blender: Merge by Distance, Degenerate Dissolve, Delete Loose, Fill Holes, Recalculate Outside, Face Orientation overlay [R35][R34]. Missing faces are usually inverted winding + one-sided material, removed degenerates, or a Nanite fallback material [INF]. Non-manifold edges matter for closed collision hulls and bakes, not always for render meshes (open planes, cards) [INF].

## Vertex counts, sections, vertex colour

- Unreal stores one vertex per unique (position, normal, tangent, UV, colour) per section: a cube = 24 [R84][R01] [DOC+EXP]. Budget by triangles and sections, not Blender vertex count.
- Each Blender material slot becomes a section / slot named after the material (`MAT_Crate`) [R06] [EXP].
- Vertex colours: `colors_type` sRGB (default) / Linear / None; `prioritize_active_color` [R26]. Unreal Vertex Color Import Option: Replace / Ignore / Override [R86]. Unreal's expected colour space for FBX vertex colour is undocumented [UNV].

## LODs

Epic documents FBX LodGroup import (Maya/Max) and Static Mesh Editor LOD Import [R60][R82][R83]. Blender has no LOD-group export; `_LOD0/_LOD1` naming is undocumented [UNV]. Dependable route: one FBX per LOD with identical origin, import LOD0, add LODs via the editor or `StaticMeshEditorSubsystem.import_lod(mesh, lod_index, filename)` [R139]. Or auto-generate (MCP `StaticMeshTools.generate_lods`, `set_lod_thresholds`). Interchange `import_lods` needs Bake Meshes on [R84].

## Nanite

- Opaque or Masked materials only (others fall back with a log warning); no morph targets; fallback mesh serves complex collision, lightmaps, some ray tracing [R80][R81] [DOC]. Epic: enable "wherever possible" [R80].
- The MCP import did **not** enable Nanite per mesh although the project had it on [R08] [EXP]. Enable with `build_nanite` on import or MCP `StaticMeshTools.set_nanite_enabled`.
- Modular kits: matching Position Precision and origins avoid cracks [R81]. Skip Generate Lightmap UVs under Nanite/Lumen [R80]. Nanite Foliage/Assemblies/Skinning are Experimental in 5.7 [R78].

## Static or skeletal, Combine Meshes

Skeletal only for bones, skinning or morphs; a hinged prop can be several statics in a Blueprint [INF]. Several meshes in one FBX become separate assets unless Combine Meshes is on [R60][R85]. **The MCP `StaticMeshTools.import_file` defaults `combine_meshes=True`** [R192]. Combining keeps the FBX origin as the pivot [INF].

## Mesh checklist

1. Unit 0.01, object at world origin, rotation/scale applied, no negative scale.
2. Merge by Distance, Delete Loose, Recalculate Outside, Face Orientation all blue.
3. Sharp edges / Smooth by Angle / Weighted Normal decided.
4. Non-Armature modifiers applied on meshes with shape keys.
5. UV0 present (tangent warnings without UVs [R03]).
6. Material slots named, no `.001`, no empty slots.
7. Temporary Triangulate last, same method as the bake.
8. Export FACE smoothing; import normals + MikkTSpace; Interchange Recompute Normals off.
9. Verify triangle count and slot names in Unreal (`get_triangle_count`, `get_material_slots`).
