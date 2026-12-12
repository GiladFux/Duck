# Lighting, cameras and scene transfer

Load for: lights too bright/black after transfer, scene looks different, Lumen vs baked lighting, exposure, HDRI, camera import, whole-scene transfer, instancing.

Rule: **transfer placement, re-author the look.** Geometry and textures can arrive correct while the scene still looks different, because lighting units, GI, exposure and tonemapping all differ.

## Lighting in Unreal

- New UE5 projects: Lumen GI and Reflections. With Lumen, lightmaps and precomputed static lighting are off, and Static-mobility lights contribute nothing [R115] [DOC]. Mobility: Static / Stationary / Movable [R116].
- Units: Directional = lux; Sky Light and emissive = cd/m2; Point/Spot/Rect = candela, lumens or unitless; 1 cd = 625 unitless; 1 cd = 1 lm/sr; point light = 4 pi sr [R113] [DOC].
- Exposure: Auto Exposure Histogram is the default metering; manual exposure = 1/2^(EV100 + compensation); "Extend default luminance range" switches Min/Max to EV100 [R112]. White image after physical lights: raise Max EV100 [R113]. The measured project had `r.DefaultFeature.AutoExposure=0` [R08].
- Tonemapper: Filmic, ACES-matching; Tone Curve Amount and Expand Gamut 0 disable the curve [R114].
- HDRI Backdrop (plugin), lat-long HDR, intensity in cd/m2 [R119]. Sky Light cubemap [R117]. Sun and Sky may need Extend Default Luminance Range [R120]. Directional Source Angle default 0.5357 deg [R118].

## Blender lights and how exporters convert

Blender light power is radiometric watts ("not the electrical Watts"); sun in W/m2 [R47] [DOC]. AgX is the default view transform since 4.0 [R43].

| Exporter | Point/Spot | Sun | Spot cone |
|---|---|---|---|
| FBX | Intensity = W x 100 x 2^exposure | same | Outer = full spot_size [R17] |
| glTF Standard | cd = W/(4 pi) x 683 | lux = W/m2 x 683 | outer = spot_size/2 [R22][R23][R24] |
| glTF Unitless | cd = W/(4 pi) | lux = W/m2 | same |
| USD | intensity = W / pi | W / 4 | spot_size/2 [R21] |

Worked numbers [INF]: 1000 W point -> ~54,000 cd (glTF Standard) or ~80 cd (Unitless). Sun strength 3 -> ~2,050 lux vs real sunlight ~100,000 lux [R174]. How Unreal's importers map these is undocumented [UNV]. Re-author intensities in Unreal.

## Matching a look [INF]

1. Blender view transform Standard; Unreal manual exposure (or Min = Max), tone curve off for raw comparison.
2. Same HDRI: Blender World vs Unreal HDRI Backdrop or Sky Light cubemap [R119][R117].
3. Re-author sun in lux and point lights in candela; add Sky Light.
4. Decide GI: Lumen (no lightmap UVs) or baked (lightmap UVs, Static/Stationary lights).

## Cameras

Exporter rotates cameras with `MAT_CONVERT_CAMERA` ("Blender is -Z, FBX is +X") and writes FocalLength (mm), FilmWidth/Height (inches), FOV, Near/FarPlane [R18][R17] [DOC]. Cine Camera: Filmback sensor (mm), Focal Length, Aperture, Manual Focus Distance (cm), near-clip override [R121][R123].
- Sequencer FBX import "will only import animation. It will not create new objects": right-click a camera binding > Import, names matched, Create Cameras when needed [R122]. FBX Scene Import brings cameras without animation [R66].
- A 5.8 report: scripted FBX import onto a spawnable camera kept transforms, not focal length or focus [R177] [COM].
- Recipe [INF]: Filmback = Blender sensor size with the same fit axis (Sensor Fit Auto uses the larger render dimension [R48]); Focal Length = Blender lens; focus in cm; check the first keyed frame; set near clip manually.
- MCP: `SequencerImportExportTools` imports FBX animation onto bindings [R192].

## Scene transfer

Routes [R66][R75][R76][R124] [DOC]:
- Legacy FBX Scene Import: actors, one actor, or a Blueprint ("the only method that supports full scene reimporting").
- Interchange Import Into Level: FBX behind `Interchange.FeatureFlags.Import.FBX.ToLevel`, glTF, GLB, MaterialX; Level Instance output since 5.5 (Beta). Epic's pages disagree on FBX support [R75][R74][R14].
- USD Stage (Beta): live, non-destructive.

FBX writes instances "with their own data", so instancing is lost; glTF has EXT_mesh_gpu_instancing, USD has experimental instancing [R28][R36][R37]. Default for games [INF]: export each unique mesh at the origin, place instances in Unreal (ISM / Level Instance). With scene import, actor transforms keep Blender placement with Y negated and Yaw = -Rz (`coordinates-units.md`).

## Dimension references

1 uu = 1 cm [R68]. Editor move grid default 10 (partly verified) [R70]. Walkable slope "around 45 degrees" [R101]. Accessible door clear width at least 32 in (815 mm) [R175]. Capsule size, step height and mannequin height: measure your project's template character [R154] [UNV for defaults]. Kit modules of 50/100/200/400 cm are a convention [INF].
