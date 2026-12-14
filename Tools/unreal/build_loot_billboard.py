"""Build the soft depth-tested halo behind rotating loot meshes, outside PIE."""
import unreal as ue


PATH = "/Game/Duck/VFX/M_LootBillboard"
COMPOSITE = """
float2 p = UV - .5;
float tier = saturate(RarityTier * .25);
float pulse = .5 + .5 * sin(Clock * 2.65 + tier * 1.4);
float r = length(p);
float2 a = abs(p);

// A quiet backing fades into the colored light, leaving no hard rim.
float halo = 1 - smoothstep(.19, .473 + .016*pulse, r);
float shade = 1 - smoothstep(.135, .32, r);
float glow = (.83 + .48*tier) * (.94 + .12*pulse);
float3 tint = AuraColor.rgb * glow;
float3 backing = lerp(tint, float3(.012,.018,.033), shade);
float coverage = halo * (.49 + .12*tier + .06*pulse) * smoothstep(.08,.23,r);

// Two small diamond glints on the horizontal axis.
float2 d = abs(a - float2(.366 + .006*pulse, 0));
float sparkle = 1 - smoothstep(.32, 1.0, dot(d, float2(46, 21)));
sparkle *= .66 + .20*tier + .14*pulse;
backing = lerp(backing, tint*1.75 + .55, sparkle);
coverage = max(coverage, sparkle);

return float4(backing, coverage);
"""


def build():
    assets = ue.EditorAssetLibrary
    mel = ue.MaterialEditingLibrary
    if assets.does_asset_exist(PATH):
        mat = assets.load_asset(PATH)
        if not isinstance(mat, ue.Material):
            raise RuntimeError(f"Expected a material at {PATH}")
        mat.modify()
        mel.delete_all_material_expressions(mat)
    else:
        folder, name = PATH.rsplit("/", 1)
        mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(
            name, folder, ue.Material, ue.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("disable_depth_test", False)

    def node(kind, x, y, **props):
        expr = mel.create_material_expression(mat, getattr(ue, "MaterialExpression" + kind), x, y)
        for key, value in props.items():
            expr.set_editor_property(key, value)
        return expr

    def link(src, channel, dest, socket):
        if not mel.connect_material_expressions(src, channel, dest, socket):
            raise RuntimeError(f"Cannot link {src}.{channel} to {dest}.{socket}")

    def custom(label, code, output_type, x, y, **sources):
        pins = []
        for name in sources:
            pin = ue.CustomInput()
            pin.set_editor_property("input_name", name)
            pins.append(pin)
        expr = node("Custom", x, y, inputs=pins, description=label,
                    code=code, output_type=output_type)
        for name, (src, channel) in sources.items():
            link(src, channel, expr, name)
        return expr

    uv = node("TextureCoordinate", -1700, -360)
    tint = node("VectorParameter", -1080, 140, parameter_name="AuraColor",
                default_value=ue.LinearColor(.38, .85, 1, 1))
    tier = node("ScalarParameter", -1080, 395, parameter_name="RarityTier", default_value=0.0)
    time = node("Time", -1080, 565)
    result = custom("Rarity glow", COMPOSITE, ue.CustomMaterialOutputType.CMOT_FLOAT4,
                    -670, 0, UV=(uv, ""),
                    AuraColor=(tint, ""), RarityTier=(tier, ""), Clock=(time, ""))
    for rgb, prop in ((True, ue.MaterialProperty.MP_EMISSIVE_COLOR),
                      (False, ue.MaterialProperty.MP_OPACITY)):
        mask = node("ComponentMask", -320, -80 if rgb else 150, r=rgb, g=rgb, b=rgb, a=not rgb)
        link(result, "", mask, "")
        if not mel.connect_material_property(mask, "", prop):
            raise RuntimeError(f"Cannot connect {prop}")
    mel.recompile_material(mat)
    if not assets.save_loaded_asset(mat, False):
        raise RuntimeError(f"Could not save {PATH}")
    return mat


if __name__ == "__main__":
    build()
