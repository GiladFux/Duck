# Materials, textures, UVs, baking and colour

Load for: white/grey or wrong materials, lost textures, too shiny/dark/washed out, inverted normal maps, blurry textures, lightmaps, baking, glass.

**Core fact: Blender node materials do not become Unreal materials.** FBX carries one Phong block; rebuild PBR in Unreal with master materials and instances.

## What the FBX exporter writes [R17][R20] [DOC, source]

One Principled BSDF is read through `PrincipledBSDFWrapper` and written as Phong:
`DiffuseColor` = base colour; `EmissiveColor`/`EmissiveFactor`; `Opacity` = alpha, `TransparencyFactor` = 1-alpha; `BumpFactor` = normal strength; `SpecularFactor` = Specular IOR Level / 2; `Shininess` = ((1-roughness)*10)^2 ("totally empirical"); `ReflectionFactor` = metallic.
Not written: IOR, Transmission, Subsurface, Coat, Sheen, Anisotropy, Thin Film [R17]. Only Image Texture nodes linked **directly** to Principled sockets survive; a Mix node or a non-Principled shader loses the texture [R46][R181]. Path Mode default AUTO; Embed Textures needs COPY [R17][R26].

## What Unreal builds

- Epic: basic materials only; "only Color and Normal will automatically be connected" [R64][R60] [DOC].
- Measured (MCP/legacy, `import_materials=True`): plain `Material`; BaseColor and Normal wired; **Metallic, Roughness, Specular, Emissive disconnected**; DefaultLit, Opaque, one-sided; same for AUTO/COPY/embed [R06] [EXP]. The MCP tool defaults `import_materials=False` [R192].
- Interchange (editor dialog 5.5+): material **instances** of `/Interchange/Materials` parents (`PhongSurfaceMaterial`, `PBRSurfaceMaterial_MR`, ...); the project log saw `FBXLegacyPhongSurfaceMaterial` instances [R74][R15][R157]. A chosen parent can be ignored in 5.7 (UE-355242) [R164] [COM].
- Glass: Glass BSDF does not export; opacity often dropped. Keep glass its own mesh and slot; master Translucent, Two Sided material with `Opacity`/`Roughness` parameters; assign an instance so reimport cannot reset it (problem-log #21, #18).

## Mapping table

| Blender | Unreal | Transfers? | Needed | Failure modes |
|---|---|---|---|---|
| Base Color image (sRGB) | Texture2D sRGB, Default | yes [EXP] | Reassign to master MI | wrong sRGB on source |
| Base Color value | Base Color param | written as DiffuseColor [DOC]; constant not seen wired | set in MI | colour shift |
| Normal Map node + Non-Color image | Normal, TC_Normalmap | yes [EXP] | check green channel | inverted green |
| Roughness value/image | Roughness | written as Shininess; constant 0.3 dropped [EXP] | rebuild; ORM G | too glossy/matte |
| Metallic value/image | Metallic | written as ReflectionFactor; 1.0 dropped [EXP] | rebuild; ORM B | sRGB left on |
| Specular IOR Level 0.5 | Specular 0.5 (~4% F0) | written as value/2 [DOC] | leave Specular 0.5 | dull if 0.25 wired |
| IOR, Transmission, Glass | Translucent master / Substrate | no | manual | opaque glass |
| Emission | Emissive Color x scalar | written, disconnected [EXP] | rebuild, scale for exposure | too dark/blown |
| Alpha | Opacity / Opacity Mask + Blend Mode | written; blend mode not set | set Blend Mode | opaque, inverted |
| Alpha clip (Math Greater Than, 4.2+) | Masked + clip value | no | manual | edge fattening |
| Coat / Sheen / Subsurface | Clear Coat / Cloth / Subsurface models, Substrate | no | manual | lost |
| Baked AO | AO or ORM R | no (FBX) | bake + pack | AO applied twice |
| Procedural (Noise, Voronoi, ColorRamp, Mix) | none | no | **bake** | missing texture |
| Vertex colour | Vertex Color node | geometry yes | wire in material | sRGB/Linear mismatch |
| Backface culling / Render Method | Two Sided, Blend Mode | no | manual | invisible backs |
| Material name | slot name + asset name | yes (`MAT_F`) [EXP] | keep stable | `.001` breaks reimport matching |

Principled v2 (4.0+): IOR Level 0.5 = no change, IOR 1.5 default [R40][R44]. Unreal Specular 0.5 is "accurate for a vast majority of materials" [R102]. Substrate is on by default only in **new** 5.7+ projects and still incomplete [R104]; author masters against Default Lit unless the project opted in [INF].

## Bake or rebuild

Usually **bake the maps, rebuild the material** [INF]:
- Plain image PBR: keep textures, build master + MI, assign by slot name.
- Procedural / Mix / ColorRamp: bake Base Color, Roughness, Metallic, AO, Normal (Cycles), pack ORM.
- Glass, water, foliage, hair, skin, cloth, car paint: Unreal shading models or Substrate.
- Static PBR prop needing all channels and no collision: consider glTF (metal/rough) [R36][R74].

Blend modes: Masked = binary with Opacity Mask Clip Value; Translucent only for real partial transparency; Two Sided separate [R103]. Blender 4.2 replaced Blend Mode with Render Method (Dithered/Blended) [R45]. Clip default 0.3333 commonly cited, unsourced [UNV].

## Colour spaces and compression

- Blender: colour textures sRGB; normal, roughness, metallic, AO, masks Non-Color [R42].
- Unreal: sRGB off for data maps; Texture Editor has Flip Green Channel, mips, LOD Bias, Texture Group, Never Stream, Max Texture Size, Power of Two Mode [R107]. Compression: Default (BC1/3/7), Normalmap (BC5), Masks (no sRGB), Grayscale, HDR [R109] (4.27 page + 5.3 enum).
- Measured: T_Color sRGB true TC_Default; T_Normal sRGB false TC_Normalmap [R06] [EXP].
- ORM = R AO, G Roughness, B Metallic, same layout as glTF [R36] [DOC+INF].
- Interchange texture pipeline: `detect_normal_map_texture`, `flip_normal_map_green_channel`, `allow_non_power_of_two`, `import_udi_ms` [R106].
- Virtual textures need power-of-two sizes; UDIMs import as one VT via `BaseName.####` [R108].

## Normal maps

Blender and glTF: tangent space, +Y (OpenGL) [R36]. Unreal expects the other green convention [R180] [COM]. Flip **once**: Blender bake Swizzle G -Y, **or** Unreal Flip Green Channel / Flip Normal Map Green Channel. Never both [R41][R107][R106]. Bake on the same triangulated mesh you export; MikkTSpace both ends [R58][R60].

## UVs and lightmaps

UV0 = material UV. Lightmap UV only for baked lighting: Generate Lightmap UVs repacks into a destination channel; Lightmap Coordinate Index must match [R110][R111]. Lumen disables lightmaps [R115]. Measured import: `lightMapResolution 64`, `lightMapCoordinateIndex 1` [R08]. Blender UV map order -> Unreal channel order is unverified [UNV]. Keep texel density consistent [INF].

## Baking in Blender (Cycles)

Selected to Active with Extrusion / Max Ray Distance or a Cage; avoid hard splits on the low poly; Normal (Tangent/Object, Swizzle), AO, Roughness, Emit, Diffuse; an active Image Texture node per material; Margin [R41]. Workflow [INF]: duplicate material, add target image (Non-Color for data), bake each pass, rewire a clean Principled before export.

## Look differences

Blender default view transform AgX (4.0+), Filmic deprecated [R43][R49]. Unreal: Auto Exposure Histogram, ACES-matching Filmic tonemapper [R112][R114]. Compare under Blender **Standard** vs Unreal manual exposure, Tone Curve Amount and Expand Gamut 0 [R112][R114] [INF]. Never judge a material across apps by eye.

## Diagnosis

| Symptom | Likely cause | Fix |
|---|---|---|
| White/grey material, lost textures | Texture not linked directly to Principled; Path Mode AUTO with moved files; `import_materials=False` (MCP default); `WorldGridMaterial` after delete+reimport | Link images directly; Path Mode COPY; assign master MI; reimport in place |
| Washed out | sRGB on a data map; tonemap comparison | per-map sRGB; compare under Standard / manual exposure |
| Too dark | Base colour sRGB off; AO doubled; auto exposure; low emissive | AO once; manual exposure |
| Too glossy | Gloss used as roughness; roughness read sRGB; Shininess trusted; Specular 1 | invert/re-bake; sRGB off; Specular 0.5 |
| Normal map inverted | green convention; object-space map as tangent | flip once; TC_Normalmap |
| Banding in normals | Default instead of Normalmap compression; 8-bit source | TC_Normalmap; 16-bit |
| Blurry | Max size, LOD bias/group, streaming, no mips, non-POT, low texel density | Texture Editor; POT; Never Stream test |
| Seams | bake margin; tangent mismatch | larger margin; MikkTSpace |
| Blotchy lightmaps | overlapping lightmap UVs; low resolution | regenerate; raise resolution, or Lumen |
| Glass opaque | Glass BSDF not exported; geometry behind glass | master glass MI; problem-log #18, #21 |

## Texture checklist

Blender: one Principled per material, images linked directly; Base Color/Emission sRGB, rest Non-Color; ORM packed; tangent-space normal; bake margin; POT sizes; names `T_<Asset>_<BC|N|ORM|E|A>` (house convention) [R150][R172]. Export Path Mode COPY or deliver textures separately.
Unreal: compression and sRGB per map; flip green once; master MI assigned by slot name; check under fixed exposure.
