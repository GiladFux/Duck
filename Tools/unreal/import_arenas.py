"""Import the meshes of build_arenas.py and make their materials: one paint for everything, cloth in the wind, the storm.

  UnrealEditor-Cmd <full path>/Duck.uproject -ExecutePythonScript="<full path>/Tools/unreal/import_arenas.py [name without SM_Arena_ | materials ...]" -unattended -RenderOffscreen
"""
import sys
from pathlib import Path

import unreal as ue

PROJECT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
sys.dont_write_bytecode = True
sys.path[:0] = [str(PROJECT / "Tools" / "unreal"), str(PROJECT / "Tools" / "blender")]
from arena_palette import PALETTE  # noqa: E402
from build_haven_materials import NOISE  # noqa: E402
from import_campaign_assets import import_glb  # noqa: E402

ASSETS, MEL = ue.EditorAssetLibrary, ue.MaterialEditingLibrary
FOLDER = "/Game/Duck/Materials/Arenas"
library = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)

EXACT, NONE, FLOOR = "exact", "none", "floor"
# Exact: what is seen is what one bumps into. Floor: level ground at height 0, joints and all. None: out of reach.
PIECES = {
    "HallFloor": FLOOR, "HallWall": NONE, "HallWallBroken": NONE, "Crow": NONE, "CrowWing": NONE, "HallSteps": EXACT, "HallPier": EXACT,
    "Chandelier": NONE, "ChandelierFallen": EXACT, "HallChain": NONE, "HallRib": NONE, "HallBanner": NONE, "HallSpires": NONE, "StormRing": NONE, "CloudSea": NONE,
    "GardenFloor": FLOOR, "Torii": NONE, "MapleRed": NONE, "MapleGold": NONE, "Lantern": EXACT, "GardenRocks": EXACT, "TeaDeck": EXACT, "LanternString": NONE, "LanternPole": NONE, "Pagoda": NONE,
    "Hills": NONE, "SunDisc": NONE, "MoonDisc": NONE, "Lilies": NONE, "Water": NONE, "Bridge": NONE, "SkyLanterns": NONE, "LeafFall": NONE,
}
SHELLS = {"StormRing": "MI_ArenaStorm", "Water": "MI_ArenaWater"}
SLOT = {"Paint": "MI_ArenaPaint", "Soft": "MI_ArenaPaint", "Cloth": "MI_ArenaCloth", "Leaves": "MI_ArenaLeaves"}


def linear(code):
    return [v / 12.92 if v <= .04045 else ((v + .055) / 1.055) ** 2.4 for v in (b / 255 for b in bytes.fromhex(code))]


TABLES = """
static const float3 Palette[%d] = { %s };
static const float3 Finish[%d] = { %s };
int Index = clamp((int)(UV.x * %d), 0, %d);
""" % (len(PALETTE), ", ".join("float3(%.4f, %.4f, %.4f)" % tuple(linear(c[0])) for c in PALETTE.values()),
       len(PALETTE), ", ".join("float3(%.3f, %.3f, %.3f)" % c[1:] for c in PALETTE.values()), len(PALETTE), len(PALETTE) - 1)
COLOR = NOISE + TABLES + """
float2 P = Offset.xy + Offset.z * float2(.6, .8);
float Brush = N.Value(P / 210) * .6 + N.Value(P / 47) * .4;
return float4(Palette[Index] * Tint.rgb * UV.y * 2 * (.93 + .14 * Brush), Finish[Index].x);
"""
GLOW = TABLES + "return float4(Palette[Index] * Finish[Index].z * Glow, Finish[Index].y);"
# Hangs from its pivot: the further down, the more it swings
SWAY = """
float Down = saturate(-Local.z / 900);
float T = TimeSec * (1.1 + 1.3 * Wind);
float Phase = Offset.x * .0031 + Offset.y * .0043;
float Swing = sin(T + Phase) * .6 + sin(T * 2.3 + Phase * 2 - Local.z * .011) * .4;
return float4(Down * Wind * (60 * Swing + 85 * (Wind > 1 ? Wind - 1 : 0)), Down * Wind * 16 * sin(T * 1.7 + Local.z * .014), Down * Down * Wind * 22 * abs(Swing), 0);
"""
# A leaf sinks through 20 m of air and starts again at the top
FALL = """
float Own = frac(UV.y * 37.13 + floor(Local.z) * .618);
float Z = fmod(Local.z + 200000 - TimeSec * (70 + 60 * Own), 2000);
float Turn = TimeSec * (.7 + Own) + Own * 40;
return float4(90 * sin(Turn), 90 * cos(Turn * .8), Z - Local.z, 0);
"""
# Still water: dark below, light lines that wander on it. Its gloss shows the sky.
WATER = NOISE + """
float2 P = Offset.xy / 420;
float Lines = 1 - smoothstep(.0, .07, N.Cells(P + TimeSec * .03, TimeSec * .35));
float Wide = N.Value(P * .35 + TimeSec * .02);
float Near = exp(-max(0, length(Offset.xy) - 5900) / 420);
float3 Color = lerp(Dark.rgb, Bright.rgb, Wide * .5 + Near * .5);
return float4(Color + Rim.rgb * Lines * (.25 + .5 * Wide), .12 + .3 * Lines);
"""
# Torn clouds and feathers race round, brightest where the wall meets the floor
STORM = NOISE + """
float Around = UV.x * 72, Up = UV.y;
float T = TimeSec;
float Slant = Around + Up * 9;
float Cloud = N.Value(float2(fmod(Slant - T * 5 + 7200, 72) * .5, Up * 7)) * .6 + N.Value(float2(fmod(Slant - T * 9 + 7200, 72) * 1.5, Up * 20 - T * .5)) * .4;
float2 Cell = float2(fmod(Slant * .7 - T * 8 + 7200, 50.4), Up * 16);
float2 In = frac(Cell) - .5;
float Chosen = step(.72, N.Hash(floor(Cell)));
float Quill = Chosen * (1 - smoothstep(.10, .16, abs(In.y + In.x * .35) + max(0, abs(In.x) - .34)));
float Foot = exp(-Up * 26);
float3 Color = lerp(Dark.rgb, Bright.rgb, smoothstep(.45, .85, Cloud) * .75);
Color = lerp(Color, Dark.rgb * .15, Quill);
Color += Rim.rgb * (Foot * (1.2 + .6 * Cloud));
float Alpha = saturate((.35 + .75 * smoothstep(.25, .7, Cloud)) * (1 - smoothstep(.16, .55, Up + .3 * (Cloud - .5))) + Foot + Quill * .8 * (1 - Up));
return float4(Color, Alpha * Fade);
"""


def save(asset):
    if not ASSETS.save_loaded_asset(asset, False):
        raise RuntimeError(f"Could not save {asset.get_path_name()}")


def asset(name, kind, factory):
    path = f"{FOLDER}/{name}"
    return ue.load_asset(path) if ASSETS.does_asset_exist(path) else ue.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, kind, factory)


class Graph:
    def __init__(self, name):
        self.mat = asset(name, ue.Material, ue.MaterialFactoryNew())
        MEL.delete_all_material_expressions(self.mat)
        self.row = -600
        self.made = {}

    def node(self, kind, x=-1100, **props):
        expr = MEL.create_material_expression(self.mat, getattr(ue, "MaterialExpression" + kind), x, self.row)
        self.row += 130
        for key, value in props.items():
            expr.set_editor_property(key, value)
        return expr

    def link(self, src, dst, pin=""):
        if not MEL.connect_material_expressions(src, "", dst, pin):
            raise RuntimeError(f"Cannot connect {pin or 'input'} in {self.mat.get_name()}")

    def source(self, name):
        """Shader inputs by name. Anything unknown is an error."""
        if name not in self.made:
            if name == "Offset":
                out = self.node("Subtract", -850)
                self.link(self.node("WorldPosition"), out, "A")
                self.link(self.node("ActorPositionWS"), out, "B")
            else:
                out = {"UV": lambda: self.node("TextureCoordinate"), "TimeSec": lambda: self.node("Time"), "Local": lambda: self.node("PreSkinnedPosition"),
                       "Glow": lambda: self.scalar("Glow", 1.), "Wind": lambda: self.scalar("Wind", .6), "Fade": lambda: self.scalar("Fade", 1.),
                       "Tint": lambda: self.vector("Tint", 1, 1, 1), "Dark": lambda: self.vector("Dark", .03, .015, .09), "Bright": lambda: self.vector("Bright", .30, .16, .75),
                       "Rim": lambda: self.vector("Rim", 1.5, .55, 3.2)}[name]()
            self.made[name] = out
        return self.made[name]

    def scalar(self, name, value):
        return self.node("ScalarParameter", parameter_name=name, default_value=value)

    def vector(self, name, *rgb):
        return self.node("VectorParameter", parameter_name=name, default_value=ue.LinearColor(*rgb, 1))

    def shader(self, code, *names):
        pins = []
        for key in names:
            pin = ue.CustomInput()
            pin.set_editor_property("input_name", key)
            pins.append(pin)
        out = self.node("Custom", -600, inputs=pins, code=code, description=self.mat.get_name(), output_type=ue.CustomMaterialOutputType.CMOT_FLOAT4)
        for key in names:
            self.link(self.source(key), out, key)
        return out

    def output(self, src, rgb, prop, through=None):
        mask = self.node("ComponentMask", -300, r=rgb, g=rgb, b=rgb, a=not rgb)
        self.link(src, mask)
        if through:
            self.link(mask, through)
            mask = through
        if not MEL.connect_material_property(mask, "", getattr(ue.MaterialProperty, "MP_" + prop)):
            raise RuntimeError(f"Cannot connect {prop}")

    def finish(self):
        MEL.recompile_material(self.mat)
        save(self.mat)


def instance(name, parent):
    mi = asset(name, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    MEL.update_material_instance(mi)
    save(mi)


def materials():
    for name, cloth in (("M_ArenaPaint", None), ("M_ArenaCloth", (SWAY, "Local", "Offset", "TimeSec", "Wind")), ("M_ArenaLeaves", (FALL, "UV", "Local", "TimeSec"))):
        g = Graph(name)
        color = g.shader(COLOR, "UV", "Offset", "Tint")
        g.output(color, True, "BASE_COLOR")
        g.output(color, False, "ROUGHNESS")
        glow = g.shader(GLOW, "UV", "Glow")
        g.output(glow, True, "EMISSIVE_COLOR")
        g.output(glow, False, "METALLIC")
        if cloth:
            g.mat.set_editor_property("two_sided", True)
            turn = g.node("Transform", -150, transform_source_type=ue.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=ue.MaterialVectorCoordTransform.TRANSFORM_WORLD)
            g.output(g.shader(*cloth), True, "WORLD_POSITION_OFFSET", turn)
        g.finish()
        instance("MI_" + name[2:], g.mat)
    g = Graph("M_ArenaWater")
    for name, color in (("Dark", (.012, .07, .085)), ("Bright", (.03, .2, .2)), ("Rim", (.25, .42, .38))):
        g.made[name] = g.vector(name, *color)
    water = g.shader(WATER, "Offset", "TimeSec", "Dark", "Bright", "Rim")
    g.output(water, True, "BASE_COLOR")
    g.output(water, False, "ROUGHNESS")
    g.finish()
    instance("MI_ArenaWater", g.mat)
    g = Graph("M_ArenaStorm")
    g.mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    g.mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    g.mat.set_editor_property("two_sided", True)
    shell = g.shader(STORM, "UV", "TimeSec", "Dark", "Bright", "Rim", "Fade")
    g.output(shell, True, "EMISSIVE_COLOR")
    g.output(shell, False, "OPACITY")
    g.finish()
    instance("MI_ArenaStorm", g.mat)


def piece(name, solid):
    path = f"/Game/Duck/Meshes/SM_Arena_{name}"
    if ASSETS.does_asset_exist(path):
        ASSETS.delete_asset(path)
    mesh = import_glb("Arena_" + name)
    slots = [str(s.get_editor_property("imported_material_slot_name")) for s in mesh.static_materials]
    for i, slot in enumerate(slots):
        made = SHELLS[name] if slot == "Shell" else SLOT[slot]
        mesh.set_material(i, ue.load_asset(f"{FOLDER}/{made}"))
    body = mesh.get_editor_property("body_setup")
    shapes = ue.KAggregateGeom()
    if solid == FLOOR:
        slab = ue.KBoxElem()
        for key, value in dict(center=ue.Vector(0, 0, -100), x=11800., y=11800., z=200.).items():
            slab.set_editor_property(key, value)
        shapes.set_editor_property("box_elems", [slab])
    body.set_editor_property("agg_geom", shapes)
    library.set_collision_complexity(mesh, {EXACT: ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE, FLOOR: ue.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX}.get(solid, ue.CollisionTraceFlag.CTF_USE_DEFAULT))
    for section, slot in enumerate(slots):
        library.enable_section_collision(mesh, solid == EXACT and slot == "Paint", 0, section)
    save(mesh)
    box = mesh.get_bounding_box()
    ue.log(f"ARENA PIECE {name} {[round(getattr(box.min, k)) for k in 'xyz']} {[round(getattr(box.max, k)) for k in 'xyz']} {mesh.get_num_triangles(0)} triangles {slots} {solid} {library.get_simple_collision_count(mesh)} shapes")


def main():
    wanted = sys.argv[1:]
    if not wanted or "materials" in wanted:
        materials()
    for name, solid in PIECES.items():
        if not wanted or name in wanted:
            piece(name, solid)
    ue.log("ARENAS DONE")


main()
