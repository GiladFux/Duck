# Troubleshooting matrix

Load first for any "it came in wrong" report, then the topic file named in the last column. For project-specific history see `problem-log.md`.

Diagnose in this order: (1) which importer ran (`GetLogEntries` pattern `FactoryCreateFile|LogInterchange`); (2) the FBX itself (`fbx_inspect.py --check`); (3) the Blender scene (`validate_blender.py`); (4) Unreal numbers (bounds, counts, slots).

| # | Issue | Likely cause | Check | Fix | Refs / file |
|---|---|---|---|---|---|
| 1 | 100x too small or big | Small: ALL/UNITS at Unit 1.0 with UnitScaleFactor ignored; metres in a 0.01 scene. Big: Apply Unit off at 0.01; cm typed at 1.0; duplicate Import Uniform Scale | `fbx_inspect --check`; Blender Unit Scale; Unreal bounds | Unit 0.01, cm authoring, Apply Unit on, one factor | R01 R09 R17 / coordinates-units |
| 2 | Rotated 90 deg | Forward/Up changed with Convert Scene off; Force Front toggled; bone axes changed; bone along +X | marker mesh; FBX `Lcl Rotation`; recorded import options | defaults -Z/Y, Convert Scene on, Force Front off, bones +Y | R02 R10 R15 / coordinates-units |
| 3 | Faces the wrong way | Built facing Blender -Y (arrives +Y) | marker nose at Unreal +X? | build facing +X; apply rotation | R10 / coordinates-units |
| 4 | Pivot offset, asset far from origin | Object not at world origin; transforms baked | Unreal bounds min/max vs 0 | move asset to origin before export | R12 / coordinates-units |
| 5 | Missing faces | inverted winding + one-sided material; degenerates; Nanite fallback material | Face Orientation; tri count vs Blender; Two Sided test; log | Recalculate Outside; fix tiny faces; Opaque/Masked for Nanite | R34 R59 R80 / meshes |
| 6 | Black shading or seams | Interchange Recompute Normals; tangent/triangulation mismatch; unwelded verts | Normal import option; triangulate before bake | import normals; MikkTSpace; triangulate in Blender; Merge by Distance | R156 R58 R60 / meshes |
| 7 | Inverted normals | negative scale; Recalculate Inside | object scale sign; Face Orientation | apply scale, Recalculate Outside | R29 R34 / meshes |
| 8 | White/grey material, lost textures | `import_materials=False` (MCP default); texture not linked directly to Principled; Path Mode AUTO with moved files; WorldGridMaterial after delete+import | material graph; texture assets; slot material | link images directly; Path Mode COPY; master MI; reimport in place | R17 R06 R07 / materials-textures |
| 9 | Too shiny or too dark | roughness/metallic not wired (always, on FBX); sRGB on data maps; AO doubled; auto exposure | material inputs; texture sRGB; manual exposure | rebuild with ORM (sRGB off); Specular 0.5; fixed exposure | R06 R107 R112 / materials-textures |
| 10 | Normal map inverted | OpenGL vs DirectX green | dents instead of bumps under a moving light | flip green once | R36 R107 R41 / materials-textures |
| 11 | Blurry textures | max size, LOD bias, streaming, no mips, non-POT, low texel density | Texture Editor; Never Stream test | POT; group/bias; resolution | R107 R108 / materials-textures |
| 12 | Lightmap artifacts | overlapping/unpadded lightmap UV; low resolution; wrong index | lightmap UV view | regenerate; set index; or Lumen | R111 R115 / materials-textures |
| 13 | Missing or wrong collision | no UCX or name mismatch; first-mesh-only; UBX dropped by MCP; auto collision off; concave hull | `aggGeom` counts; `show COLLISION` | exact `UCX_<FBX object>_NN`; one mesh per FBX; convex pieces | R05 R60 R15 / collision-physics |
| 14 | Collision imported as visible geometry | prefix/name mismatch; collision in another FBX; second render mesh first | extra assets after import; bounds include hulls | rename to the exact FBX object name; same FBX | R05 R60 / collision-physics |
| 15 | Bad deformation | >4/8 influences; unnormalised; transforms applied after binding; Apply Transform on | weight paint; FBX node scale | Limit Total/Normalize; apply before rigging | R89 R29 R16 / rigging-animation |
| 16 | Skeleton mismatch, extra/missing bones | armature object name (extra root); `root1`; `_end`; Only Deform differences | `get_bone_names`; `fbx_inspect --check` prediction | Layout A/B; `add_leaf_bones=False`; same deform set | R04 R13 R16 / rigging-animation |
| 17 | Sockets or physics 100x out, size right | armature node `Lcl Scaling 100` or UnitScaleFactor 100 | `fbx_inspect --check` | re-author in cm (problem-log #10) | R09 / rigging-animation |
| 18 | Animation wrong scale/orientation | anim FBX exported with different settings than the mesh; other skeleton | compare both FBX headers | same settings; mesh's own skeleton | R09 R62 / rigging-animation |
| 19 | Root motion offset | armature object animated instead of root bone; Root Lock; mode | root bone track; Enable Root Motion | animate `root` (Layout A) | R90 R163 / rigging-animation |
| 20 | No morph targets | Import Morph Targets off (MCP tool); non-Armature modifier dropped the keys | `get_morph_target_names`; FBX has BlendShape? | editor dialog or `ue_import.py`; apply modifiers first | R11 R17 / rigging-animation |
| 21 | Animation-only FBX "produced no assets" | MCP path cannot import animation-only FBX | | editor dialog (Skeleton set, Import Mesh off) or `ue_import.py` kind `anim` | R15 / rigging-animation |
| 22 | Duplicated materials after reimport | Import Materials left on; renamed Blender materials; Interchange new instances | count M_/MI_ assets | materials off after first import; stable names | R105 R64 R157 / automation-validation |
| 23 | Slots or sections change | slot reorder/rename; Reorder Material to FBX Order; Combine Meshes toggled | snapshot slot names before/after | never reorder; append slots; option off | R141 R86 R64 R179 / automation-validation |
| 24 | Reimport changes things | Interchange reapplies stored pipeline; recompute normals; physics shapes bone-local; stale source path | snapshot diff; `get_first_filename` | pin settings; fix in source; re-fit physics; re-point source | R75 R138 R144 R15 / automation-validation |
| 25 | Scene looks different, lights black or blinding | light units, Lumen, auto exposure, tonemapper | manual exposure comparison | re-author lights in Unreal | R113 R115 R112 / lighting-cameras-scene |
| 26 | Static mesh import "nothing to import ... chosen pipeline options" | editor dialog pipeline (cause unknown) | | MCP `StaticMeshTools.import_file` for cm FBX | R15 (problem-log #25) |
