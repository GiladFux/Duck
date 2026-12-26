"""Import the 5 new Sanctum boss-arena GLBs and upgrade M_SanctumPavement & SM_SanctumPier.

Run inside Unreal Editor (outside PIE) via unreal-mcp PythonScriptingTools.
"""
from pathlib import Path
import sys
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_sanctum

ASSETS = ue.EditorAssetLibrary
MEL = ue.MaterialEditingLibrary

NEW_MESHES = (
    'SanctumColossusPillar',
    'SanctumChandelier',
    'SanctumBrazierTower',
    'SanctumGnarledRoot',
    'SanctumEclipseMonolith',
)

SLOT_MAP = {
    'BossObsidian': '/Game/Duck/Materials/Highlands/MI_Jet',
    'BossStone': '/Game/Duck/Materials/Highlands/MI_Jet',
    'WetSlate': '/Game/Duck/Materials/Highlands/MI_WetSlate',
    'RuinStone': '/Game/Duck/Materials/Highlands/MI_Castle',
    'BossGold': '/Game/Duck/Materials/Instances/MI_BossGold',
    'RuinTrimGold': '/Game/Duck/Materials/Highlands/MI_Gold',
    'LanternGlow': '/Game/Duck/Materials/Highlands/MI_LanternGlow',
    'ChargerMagma': '/Game/Duck/Materials/Instances/MI_ForgeEmber',
    'BossCore': '/Game/Duck/Materials/Instances/MI_BossCore',
    'BossRuneFloor': '/Game/Duck/Materials/Highlands/MI_LanternGlow',
}


def bind_slots(mesh, override_map=None):
    mapping = dict(SLOT_MAP)
    if override_map:
        mapping.update(override_map)
    bound = []
    for i, slot in enumerate(mesh.static_materials):
        key = str(slot.get_editor_property('imported_material_slot_name')).removeprefix('M_')
        target = mapping.get(key)
        if not target:
            target = '/Game/Duck/Materials/Instances/MI_' + key
        mi = ASSETS.load_asset(target)
        if not mi:
            # Fallback to Instances folder if Highlands variant missing
            mi = ASSETS.load_asset('/Game/Duck/Materials/Instances/MI_' + key)
        if not mi:
            raise RuntimeError(f'Missing material for slot {key} ({target}) on {mesh.get_name()}')
        mesh.set_material(i, mi)
        bound.append((key, mi.get_name()))
    ASSETS.save_loaded_asset(mesh, False)
    return bound


def upgrade_sanctum_pavement():
    """Upgrade M_SanctumPavement to wet obsidian-slate flagstones with glowing gilded rose & E-W processional aisle."""
    mat_path = '/Game/Duck/Materials/Highlands/M_SanctumPavement'
    tex_base = '/Game/Duck/Textures/Highlands/'
    mat = ASSETS.load_asset(mat_path)
    if not mat:
        raise RuntimeError(f'Missing {mat_path}')

    MEL.delete_all_material_expressions(mat)
    mat.set_editor_property('tangent_space_normal', False)

    def node(cls, x, y, **props):
        n = MEL.create_material_expression(mat, getattr(ue, 'MaterialExpression' + cls), x, y)
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n

    def shader(desc, code, out_type, x, y, **inputs):
        c = node('Custom', x, y, description=desc, code=code.strip())
        c.set_editor_property('output_type', getattr(ue.CustomMaterialOutputType, f'CMOT_FLOAT{out_type}'))
        pins = []
        for k, v in inputs.items():
            pin = ue.CustomInput()
            pin.set_editor_property('input_name', k)
            pins.append(pin)
        c.set_editor_property('inputs', pins)
        for k, v in inputs.items():
            MEL.connect_material_expressions(v, '', c, k)
        return c

    pos = node('WorldPosition', -1700, -480)
    local = node('VertexInterpolator', -1460, -240)
    MEL.connect_material_expressions(node('PreSkinnedPosition', -1750, -240), '', local, '')
    time_node = node('Time', -1700, -680)
    color = node('TextureObject', -1700, 40, texture=ASSETS.load_asset(tex_base + 'T_monastery_stone_floor_Color'))
    relief = node('TextureObject', -1700, 320,
                  texture=ASSETS.load_asset(tex_base + 'T_monastery_stone_floor_Normal'),
                  sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_NORMAL)

    # Wet obsidian flagstones + twelve-petal gilded rose + grand East-West processional aisle
    surface = shader('Obsidian sanctum rose and processional aisle', """
float2 q = LocalCM.xy;
float dist = length(q);
float angle = atan2(q.y, q.x + 0.001);
float2 tile = P.xy / 480.0;
float3 grain = Texture2DSample(Stone, StoneSampler, tile).rgb;
float v = dot(grain, float3(0.36, 0.48, 0.16));

// Monumental twelve-petal gilded compass rose & concentric dueling rings
float petal = abs(sin(6.0 * angle));
float flower = abs(dist - (210.0 + 515.0 * petal));
float outer = abs(dist - 1300.0);
float twist = abs(outer - abs(54.0 * sin(42.0 * angle)));
float band = min(abs(outer - 74.0), abs(outer - 98.0));
float spokes = abs(sin(6.0 * angle)) * dist / 6.0;
float border = min(abs(dist - 755.0), abs(dist - 782.0));
float lineD = min(min(flower, border), min(band, twist));
lineD = min(lineD, min(abs(dist - 184.0), abs(dist - 158.0)));
lineD = min(lineD, abs(abs(dist - 1965.0) - 38.0));
if (dist > 782.0 && dist < 1200.0) lineD = min(lineD, abs(spokes - 14.0));

// Grand East-West ceremonial processional aisle (leading from player entrance to Boss & Apse)
float aisleMask = step(abs(q.y), 245.0) * step(185.0, abs(q.x)) * step(abs(q.x), 2050.0);
float aisleRails = min(abs(abs(q.y) - 215.0), abs(abs(q.y) - 188.0));
float aisleRunes = abs(frac(q.x / 180.0) - 0.5) * 180.0;
float aisleCross = max(aisleRunes - 6.0, abs(q.y) - 184.0);
float aisleD = min(aisleRails, max(aisleCross, 0.0) + 2.0);
if (aisleMask > 0.5) lineD = min(lineD, aisleD);

float aa = clamp(fwidth(dist) * 0.75, 0.6, 5.0);
float brass = (1.0 - smoothstep(1.2, 5.2 + aa, lineD)) * smoothstep(0.014, 0.10, v);

// Deep wet dark basalt/obsidian flagstones with subtle aisle contrast & outer darkening
float3 obsidian = float3(0.068, 0.072, 0.095);
float3 innerSlate = float3(0.115, 0.120, 0.155);
float3 base = lerp(obsidian, innerSlate, step(outer, 98.0) * 0.65 + aisleMask * 0.35);
base *= 0.80 + 0.26 * sin(3.0 * angle + dist * 0.007);
float rimFade = lerp(1.0, 0.58, smoothstep(1400.0, 2150.0, dist));
float3 tileRGB = base * (0.035 + 1.15 * v) * rimFade;

// Burnished dark-gold inlay
float3 metalRGB = float3(0.72, 0.46, 0.14) * (0.68 + 1.25 * v);
return float4(lerp(tileRGB, metalRGB, brass), clamp(brass * 0.82, 0.0, 0.88));
""", 4, -920, -340, P=pos, LocalCM=local, Stone=color)

    m_rgb = node('ComponentMask', -480, -380, r=True, g=True, b=True, a=False)
    MEL.connect_material_expressions(surface, '', m_rgb, '')
    MEL.connect_material_property(m_rgb, '', ue.MaterialProperty.MP_BASE_COLOR)

    m_met = node('ComponentMask', -480, -190, r=False, g=False, b=False, a=True)
    MEL.connect_material_expressions(surface, '', m_met, '')
    MEL.connect_material_property(m_met, '', ue.MaterialProperty.MP_METALLIC)

    # Subtle glowing ancient gilded rune embers in the recessed core rings & aisle edges
    emissive = shader('Sanctum gilded rune shimmer', """
float2 q = LocalCM.xy;
float dist = length(q);
float angle = atan2(q.y, q.x + 0.001);
float petal = abs(sin(6.0 * angle));
float flower = abs(dist - (210.0 + 515.0 * petal));
float ring1 = abs(dist - 171.0);
float ring2 = abs(dist - 1300.0);
float ring3 = abs(dist - 1965.0);
float aisleEdge = abs(abs(q.y) - 201.0) + (1.0 - step(185.0, abs(q.x)) * step(abs(q.x), 2050.0)) * 500.0;
float d = min(min(flower, ring1), min(min(ring2, ring3), aisleEdge));
float aa = clamp(fwidth(dist) * 0.8, 1.0, 6.0);
float mask = 1.0 - smoothstep(1.0, 4.2 + aa, d);
float pulse = 0.78 + 0.22 * sin(T * 1.45 - dist * 0.004);
return float3(1.15, 0.56, 0.14) * mask * pulse * 0.65;
""", 3, -820, -40, LocalCM=local, T=time_node)
    MEL.connect_material_property(emissive, '', ue.MaterialProperty.MP_EMISSIVE_COLOR)

    norm = shader('Pitted wet obsidian flagstones', """
float2 relief = Texture2DSample(StoneNormal, StoneNormalSampler, P.xy / 480.0).rg * 2.0 - 1.0;
return normalize(float3(0.58 * relief, 1.0));
""", 3, -820, 220, P=pos, StoneNormal=relief)
    MEL.connect_material_property(norm, '', ue.MaterialProperty.MP_NORMAL)

    # Rain-slick wet mirror puddle roughness so chandeliers, braziers & storm sky reflect across floor!
    rough = shader('Rain-slick obsidian reflections', """
float3 g = Texture2DSample(Stone, StoneSampler, P.xy / 480.0).rgb;
float pools = sin(P.x * 0.0045 + sin(P.y * 0.009)) * cos(P.y * 0.0042 + P.x * 0.0018);
float wet = smoothstep(-0.15, 0.45, pools);
return lerp(clamp(0.30 + g.r * 0.42, 0.22, 0.48), 0.16, wet * 0.72);
""", 1, -780, 460, P=pos, Stone=color)
    MEL.connect_material_property(rough, '', ue.MaterialProperty.MP_ROUGHNESS)

    MEL.recompile_material(mat)
    ASSETS.save_loaded_asset(mat, False)
    mi = ASSETS.load_asset('/Game/Duck/Materials/Highlands/MI_Pavement')
    if mi:
        ASSETS.save_loaded_asset(mi, False)
    return 'M_SanctumPavement upgraded'


def run():
    results = {}
    for name in NEW_MESHES:
        mesh = import_sanctum.import_glb(name)
        if name in ('SanctumColossusPillar', 'SanctumBrazierTower', 'SanctumGnarledRoot'):
            mesh.get_editor_property('body_setup').set_editor_property(
                'collision_trace_flag', ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        slots = bind_slots(mesh)
        results[name] = {'slots': slots, 'bounds': str(mesh.get_bounding_box())}

    # Also upgrade SM_SanctumPier to dark obsidian + gold + warm glowing rune seam
    pier = ASSETS.load_asset('/Game/Duck/Meshes/SM_SanctumPier')
    if pier:
        results['SanctumPier'] = bind_slots(pier, {
            'BossStone': '/Game/Duck/Materials/Highlands/MI_Jet',
            'RuinStone': '/Game/Duck/Materials/Highlands/MI_WetSlate',
            'RuinTrimGold': '/Game/Duck/Materials/Instances/MI_BossGold',
            'BossRuneFloor': '/Game/Duck/Materials/Highlands/MI_LanternGlow',
        })

    results['pavement'] = upgrade_sanctum_pavement()
    return results


if __name__ == '__main__':
    print(run())
