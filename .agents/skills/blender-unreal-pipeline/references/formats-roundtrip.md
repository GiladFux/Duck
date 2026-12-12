# Formats, importers and the Unreal-to-Blender round trip

Load for: choosing FBX vs glTF vs USD vs Alembic vs OBJ, "which importer ran", Interchange differences, exporting from Unreal back to Blender.

## Which importer ran

- **Interchange** is the default for FBX asset imports in the Content Browser since UE 5.5 (Epic staff, 5.5 notes: production ready for assets, beta for level import); Epic's 5.8 page still calls FBX-via-Interchange Experimental [R75][R76][R155] [DOC/COM].
- **MCP `import_file` tools use the legacy `FbxFactory`** even with `Interchange.FeatureFlags.Import.FBX = true` (log: `FactoryCreateFile: StaticMesh with FbxFactory`) [R08] [EXP]. Every [EXP] result in this skill is from that path.
- How a scripted `AssetImportTask` chooses is undocumented [UNV]. **Check the log after every import** (MCP `LogsToolset.GetLogEntries`): `LogFactory ... FbxFactory` vs `LogInterchange*`.
- `Interchange.FeatureFlags.Import.FBX False` returns FBX to the legacy importer; disabling the plugins also removes Interchange textures, glTF, MaterialX [R155] [COM, Epic staff].
- Expect on Interchange [R156][R157][R168] [COM]: material instances instead of materials, normals recomputed unless disabled, parity gaps (sockets, material count; UE-243553, 5.5-5.6). Re-run the smoke test on the Content Browser path of your engine version.

## Format matrix

D dependable for this exporter/importer pair; I importer- or option-dependent; U unsupported/lost; ? unverified. Synthesis of [R65][R60][R36][R37][R38][R39][R124][R125][R126][R127][R66][R74].

| Feature | FBX -> legacy/Interchange | glTF -> Interchange | USD -> Stage / Interchange USD | Alembic | OBJ | Datasmith |
|---|---|---|---|---|---|---|
| Static geometry | D [EXP] | D | D | D (tri/quad) | D | U (no Blender exporter) |
| Skeletal + skinning | D (naming/scale rules) [EXP] | I (4 influences, COM) | I (UsdSkel) | U | U | U |
| Animation | D baked [EXP] | I | I | I (geometry cache) | U | U |
| Morph targets | I (needs Import Morph Targets) [EXP] | I | I | U | U | U |
| Materials | I: Phong; colour + normal only [EXP] | I: metal/rough to Epic parents | I: UsdPreviewSurface/MaterialX | U | I (MTL) | U |
| Textures | I (path mode) [EXP] | I (GLB embeds; PNG/JPEG) | I | U | I | U |
| UVs | D | D | D | D | D | U |
| Normals/tangents | D legacy [EXP]; I Interchange | I | I | I | I | U |
| Vertex colour | D | I | I | ? | D | U |
| Collision | D (`UCX_`) [EXP] | U | ? | U | U | U |
| Sockets | D (`SOCKET_` on a single mesh) [DOC] | U | ? | U | U | U |
| Cameras / lights | I (re-author) | I | I | U/? | U | U |
| Hierarchy | D meshes/armature | I | D | I | U | U |
| Instancing | U | I | I | I | U | U |

**Choice** [INF]: FBX for anything skeletal, animated, with collision, sockets or morphs. glTF/GLB for static PBR props and light scene import. USD for scene assembly and live stages (Beta). Alembic for deforming caches. OBJ only for raw static geometry. Datasmith: Blender is not in Epic's supported list [R126]; a community add-on is deprecated.

Blender side: export is still the Python FBX add-on; Blender 4.5+ has a new C++ FBX **importer** and the old importer is "FBX (Legacy)" [R27][R28][R187]. Epic's Send to Unreal / UE to Rigify continue as community forks [R190][R170][R171] [COM].

## Unreal to Blender

Unreal exporters: `StaticMeshExporterFBX`, `SkeletalMeshExporterFBX`, `AnimSequenceExporterFBX`, `LevelExporterFBX`, OBJ, glTF, USD; textures to TGA/PNG/EXR/HDR/BMP/JPEG/DDS [R128]. `unreal.FbxExportOption`: `ascii`, `fbx_export_compatibility` (2013 default), `force_front_x_axis` ("instead of default -Y"), `collision`, `export_morph_targets`, `vertex_color`, `level_of_detail`, `export_source_mesh`, `bake_material_inputs`, `map_skeletal_motion_to_root` [R129].

- Nanite meshes exported fallback data in 5.0/5.1 (UE-172208, fix slated 5.3) [R165] [COM].
- **Recoverable** [INF]: topology, UVs, vertex colours, skeleton names and hierarchy, weights, morph targets, baked animation, UCX collision. **Lost**: material graphs (baked inputs at best), physics asset, anim blueprints, LOD screen sizes, Interchange settings, lightmap settings, engine lights.
- Blender 5.2 new importer: Scale, Custom Normals, Vertex Colors, Ignore Leaf Bones, Layered Animation; **no bone-orientation option**. The legacy importer keeps Automatic Bone Orientation and bone axes [R27][R28]. FBX bones look -X aligned in Blender, which "does not affect skinning or animation" [R28].
- Mannequin walkthroughs (UE4 era) [R173] [COM]: delete the empty above the armature (it becomes an extra root bone on re-export), do not move bones in Edit/Pose mode, do not reconnect chains.

Procedure [INF]:
1. Export from Unreal: FBX, Force Front XAxis off, morph targets on, collision on for statics.
2. Import into a **cm scene (Unit 0.01)**: 1 cm = 1 BU. Check armature object scale; remove the empty above it with Clear Parent Keep Transform.
3. Edit geometry and weights only. Do not rename, reparent or reorient bones.
4. Re-export with the skeletal settings in `settings-reference.md` and the same armature-object layout. Reimport **in place**. Interchange Import Content Type can do Geometry Only or Skinning Weights Only [R74].
5. Diff bones, bounds, slot names against the original (`automation-validation.md`).
