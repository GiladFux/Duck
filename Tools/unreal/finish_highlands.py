"""Run from Unreal Python outside play, after exporting the seven Blender scripts."""
import sys
from pathlib import Path
import unreal as ue

project = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
if str(project / "Tools/unreal") not in sys.path:
    sys.path.insert(0, str(project / "Tools/unreal"))
from build_field_materials import material, node, link, output, shader, mask, finish, mel, assets

textures = '/Game/Duck/Textures/Highlands/'
materials = '/Game/Duck/Materials/Highlands/'
meshes = '/Game/Duck/Meshes/SM_'


def save(asset):
    if not assets.save_loaded_asset(asset, False):
        raise RuntimeError(f'Failed to save {asset.get_path_name()}')


def import_surfaces():
    tasks = []
    for source in sorted((project / 'AssetsStaging/Textures/Highlands').glob('T_*.jpg')):
        task = ue.AssetImportTask()
        task.filename = str(source)
        task.destination_path = textures.rstrip('/')
        task.automated = True
        task.replace_existing = True
        tasks.append(task)
    if len(tasks) != 18:
        raise RuntimeError('Expected 18 source textures for the Highlands')
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for task in tasks:
        tex, = task.get_objects()
        kind = tex.get_name().split('_')[-1]
        compression = {'Normal':'NORMALMAP','Rough':'MASKS','Color':'DEFAULT'}[kind]
        tex.set_editor_property('compression_settings',getattr(ue.TextureCompressionSettings,'TC_'+compression))
        tex.set_editor_property('srgb',kind=='Color')
        save(tex)
    return len(tasks)


def world_material():
    mat = material(materials + 'M_Weathered')
    mat.set_editor_property('tangent_space_normal',False)
    p = node(mat,'WorldPosition',-1650,-800,world_position_shader_offset=ue.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    n = node(mat,'Transform',-1650,-560,transform_source_type=ue.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_TANGENT,
             transform_type=ue.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    link(node(mat,'Constant3Vector',-1900,-560,constant=ue.LinearColor(0,0,1,1)),n,'')
    scale = node(mat,'ScalarParameter',-1640,-350,parameter_name='TileCM',default_value=300.)
    tint = node(mat,'VectorParameter',-1640,-160,parameter_name='Tint',default_value=ue.LinearColor(1,1,1,1))
    maps = {}
    for i,(kind,sampler) in enumerate([('Color','COLOR'),('Normal','NORMAL'),('Rough','MASKS')]):
        maps[kind]=node(mat,'TextureObjectParameter',-1580,75+255*i,parameter_name=kind+'Map',
                        texture=assets.load_asset(textures+'T_rock_face_03_'+kind),
                        sampler_type=getattr(ue.MaterialSamplerType,'SAMPLERTYPE_'+sampler))
    # Tangents on the imported mesh are unrelated to these world projections.
    common = """
float3 q = PosCM / max(1.,Period);
float3 axisN = normalize(Geo);
float3 w = pow(abs(axisN), 5.);
w /= max(.001, w.x+w.y+w.z);
float2 a = float2(q.y,-q.z);
float2 b = float2(q.x,-q.z);
float2 c = q.xy;
"""
    result = shader(mat,'Mineral grain and broad stains',common+"""
float3 rgb = Texture2DSample(Albedo,AlbedoSampler,a).rgb * w.x
           + Texture2DSample(Albedo,AlbedoSampler,b).rgb * w.y
           + Texture2DSample(Albedo,AlbedoSampler,c).rgb * w.z;
float r = Texture2DSample(Micro,MicroSampler,a).r*w.x
        + Texture2DSample(Micro,MicroSampler,b).r*w.y
        + Texture2DSample(Micro,MicroSampler,c).r*w.z;
float patch = sin(dot(PosCM,float3(.0024,.004,.007))+.7*sin(PosCM.y*.008)) * cos(PosCM.x*.003-PosCM.z*.006);
float3 dye = lerp(rgb,dot(rgb,float3(.299,.587,.114)).xxx,.35)*Pigment;
return float4(saturate(dye*(.95+.21*patch)), clamp(r+FinishBias,.22,.96));
""",4,-880,-530,PosCM=p,Geo=n,Period=scale,Pigment=tint,Albedo=maps['Color'],Micro=maps['Rough'],
                    FinishBias=node(mat,'ScalarParameter',-1300,850,parameter_name='FinishBias',default_value=.0))
    output(mask(mat,result,True,-440,-600),'BASE_COLOR')
    output(mask(mat,result,False,-440,-400),'ROUGHNESS')
    bump = shader(mat,'World normal from projected BC5 slopes',common+"""
float2 nx = Texture2DSample(Relief,ReliefSampler,a).rg * 2.-1.;
float2 ny = Texture2DSample(Relief,ReliefSampler,b).rg * 2.-1.;
float2 nz = Texture2DSample(Relief,ReliefSampler,c).rg * 2.-1.;
float3 slope = float3(0,nx.x,-nx.y)*w.x + float3(ny.x,0,-ny.y)*w.y + float3(nz,0)*w.z;
return normalize(axisN + (slope - axisN*dot(axisN,slope))*Strength);
""",3,-720,120,PosCM=p,Geo=n,Period=scale,Relief=maps['Normal'],
                  Strength=node(mat,'ScalarParameter',-1200,1080,parameter_name='Strength',default_value=.75))
    output(bump,'NORMAL')
    output(node(mat,'ScalarParameter',-400,450,parameter_name='Metal',default_value=0.),'METALLIC')
    finish(mat,ue.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    return mat.get_name()


def instance(name, parent, **values):
    path=materials+'MI_'+name
    mi=assets.load_asset(path) if assets.does_asset_exist(path) else ue.AssetToolsHelpers.get_asset_tools().create_asset(
        'MI_'+name,materials.rstrip('/'),ue.MaterialInstanceConstant,ue.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi,assets.load_asset(parent))
    for key,value in values.items():
        if isinstance(value,tuple):
            ok=mel.set_material_instance_vector_parameter_value(mi,key,ue.LinearColor(*value,1))
        elif isinstance(value,str):
            ok=mel.set_material_instance_texture_parameter_value(mi,key,assets.load_asset(value))
        else:
            ok=mel.set_material_instance_scalar_parameter_value(mi,key,value)
        if not ok:
            raise ValueError((name,key,value))
    mel.update_material_instance(mi)
    save(mi)


def palette():
    def surface(name, scan, size, pigment, strength=.8, bias=0., metal=0.):
        maps = {k+'Map':textures+'T_'+scan+'_'+k for k in ['Color','Normal','Rough']}
        instance(name,materials+'M_Weathered',TileCM=size,Tint=pigment,Strength=strength,FinishBias=bias,Metal=metal,**maps)
    rock='rock_face_03'
    wall='mossy_sandstone'
    flags='monastery_stone_floor'
    bark='japanese_cedar_bark'
    surface('Ashlar',rock,230,(.82,1.02,1.24))
    surface('AshlarLight',rock,185,(1.26,1.48,1.71))
    surface('AshlarDark',rock,260,(.4,.55,.71))
    surface('Bronze',rock,115,(1.48,1.,.45),.3,-.32,.68)
    surface('Moss',rock,125,(.24,.45,.15),1.)
    surface('Castle',wall,345,(.78,1.,1.55))
    surface('Bark',bark,230,(1.,1.23,1.39))
    surface('BarkLight',bark,480,(2.86,3.1,3.4))
    surface('Meadow','leafy_grass',365,(.34,.58,.26))
    surface('Trail','stony_dirt_path',340,(1.56,1.64,1.46),.78,-.14)
    surface('Courtyard',flags,495,(.92,1.21,1.45),.84,-.15)
    surface('WetSlate',flags,615,(.35,.57,.88),.63,-.31)
    surface('Jet',rock,345,(.16,.28,.44),.72,-.21)
    surface('Cliff',rock,925,(.48,.74,.91))
    surface('RidgeNear',rock,1800,(.38,.62,.86),.38,.12)
    surface('RidgeFar',rock,2600,(.72,1.08,1.58),.28,.18)
    surface('Snow',rock,1700,(2.1,3.2,4.6),.22,.15)
    surface('RidgePine',rock,600,(.11,.23,.24),.25,.14)
    for name,h,travel,shade,sun in [
        ('Amber',820,11,(.35,.044,.005),(.95,.225,.018)),
        ('Russet',820,9,(.135,.008,.002),(.55,.054,.004)),
        ('Honey',820,10,(.46,.104,.008),(.98,.46,.046)),
        ('Pine',700,7,(.009,.024,.022),(.058,.136,.076)),
        ('Sage',700,7,(.026,.061,.035),(.16,.23,.105)),
        ('Gold',4300,18,(.54,.2,.013),(1.,.72,.115)),
        ('Sun',4300,22,(.86,.42,.029),(1.,.96,.46)),
        ('Ivy',920,3,(.022,.034,.008),(.086,.125,.032)),
        ('IvyLight',920,4,(.036,.058,.013),(.21,.23,.057)),
        ('MeadowGrass',68,12,(.056,.072,.018),(.236,.285,.082)),
        ('GrassBlade',56,8,(.083,.091,.026),(.4,.37,.095)),
        ('GoldenFlowers',78,14,(.28,.154,.052),(.96,.83,.57)),
    ]:
        instance(name,'/Game/Duck/Materials/M_FieldWind',TipHeight=h,TravelCM=travel,BaseColor=shade,AccentColor=sun)


def drift():
    mat=material(materials+'M_FallingLeaves')
    mat.set_editor_property('two_sided',True)
    mat.set_editor_property('blend_mode',ue.BlendMode.BLEND_MASKED)
    pins=dict(Seed=node(mat,'PerInstanceRandom',-1150,300),
              UV=node(mat,'TextureCoordinate',-1150,40),
              Clock=node(mat,'Time',-1150,-260))
    cycle="""
float phase=frac(UV.x*73.91 + Seed);
float age=frac(Clock*(.085+.065*phase) + Seed + UV.x);
"""
    output(shader(mat,'Drifting in the lee of the canopy',cycle+"""
float spin=phase*6.283+age*12.;
float swing=sin(spin)+.34*sin(2.3*spin);
return float3(175.*age+43.*swing,62.*cos(spin*.72)+32.*sin(.63*Clock+Seed),
              550.-age*573.-UV.y*600.+14.*swing);
""",3,-650,410,**pins),'WORLD_POSITION_OFFSET')
    output(shader(mat,'Fade below grass and inside branches',cycle+"""
return PerFade * (1.-smoothstep(.89,.998,age))*smoothstep(.001,.085,age);
""",1,-540,150,**pins,PerFade=node(mat,'PerInstanceFadeAmount',-980,600)),'OPACITY_MASK')
    output(shader(mat,'Autumn red to gold',"""
return lerp(float3(.48,.047,.008),float3(.99,.58,.048),frac(UV.x*43.73));
""",3,-490,-375,UV=pins['UV']),'BASE_COLOR')
    output(node(mat,'Constant',-440,-105,r=.74),'ROUGHNESS')
    finish(mat,ue.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    instance('LeafDrift',materials+'M_FallingLeaves')


def inlay():
    # Read the original undeformed local coordinates. These meshes share
    # a 22 m flat disc, scaled to a 57 m arena by DuckWorldBuilder.
    mat=material(materials+'M_SanctumPavement')
    mat.set_editor_property('tangent_space_normal',False)
    pos=node(mat,'WorldPosition',-1700,-440)
    local=node(mat,'VertexInterpolator',-1460,-220)
    link(node(mat,'PreSkinnedPosition',-1750,-220),local,'')
    color=node(mat,'TextureObject',-1700,20,texture=assets.load_asset(textures+'T_monastery_stone_floor_Color'))
    relief=node(mat,'TextureObject',-1700,300,texture=assets.load_asset(textures+'T_monastery_stone_floor_Normal'),
                sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    marble=shader(mat,'Twelve-petal brass and slate rose',"""
float2 q=LocalCM.xy;
float dist=length(q);
float angle=atan2(q.y,q.x+.001);
float2 tile=P.xy/525.;
float3 grain=Texture2DSample(Stone,StoneSampler,tile).rgb;
float v=dot(grain,float3(.36,.48,.16));
float petal=abs(sin(6.*angle));
float flower=abs(dist-(205.+505.*petal));
float outer=abs(dist-1300.);
float twist=abs(outer-abs(52.*sin(42.*angle)));
float band=min(abs(outer-72.),abs(outer-94.));
float spokes=abs(sin(6.*angle))*dist/6.;
float border=min(abs(dist-755.),abs(dist-780.));
float lineD=min(min(flower,border),min(band,twist));
lineD=min(lineD, min(abs(dist-182.),abs(dist-160.)));
lineD=min(lineD, abs(abs(dist-1965.)-36.));
if (dist>780. && dist<1200.) lineD=min(lineD,abs(spokes-13.));
float aa=clamp(fwidth(dist)*.7,.6,5.);
float brass=(1.-smoothstep(1.,4.5+aa,lineD))*smoothstep(.019,.12,v);
float3 base=lerp(float3(.29,.445,.59),float3(.65,.77,.81),step(outer,94.));
base*=.82+.24*sin(3.*angle+dist*.007);
float3 tileRGB=base*(.023+v);
float3 metalRGB=float3(.54,.32,.102)*(.65+1.35*v);
return float4(lerp(tileRGB,metalRGB,brass),brass*.66);
""",4,-920,-310,P=pos,LocalCM=local,Stone=color)
    output(mask(mat,marble,True,-470,-350),'BASE_COLOR')
    output(mask(mat,marble,False,-470,-160),'METALLIC')
    output(shader(mat,'Pitted flagstones',"""
float2 relief = Texture2DSample(StoneNormal,StoneNormalSampler,P.xy/525.).rg * 2.-1.;
return normalize(float3(.52*relief,1.));
""",3,-810,245,P=pos,StoneNormal=relief),'NORMAL')
    output(shader(mat,'Rain in the joints',"""
float3 g=Texture2DSample(Stone,StoneSampler,P.xy/525.).rgb;
float pools=sin(P.x*.006+sin(P.y*.013))*cos(P.y*.005+P.x*.001);
return clamp(.31+g.r+.12*pools,.23,.64);
""",1,-750,500,P=pos,Stone=color),'ROUGHNESS')
    mel.recompile_material(mat)
    save(mat)
    instance('Pavement',materials+'M_SanctumPavement')


def lantern():
    mat=material(materials+'M_Lantern')
    mat.set_editor_property('two_sided',True)
    mat.set_editor_property('shading_model',ue.MaterialShadingModel.MSM_UNLIT)
    output(shader(mat,'Warm flame behind amber glass',"""
float pulse = .94+.04*sin(6.4*T+P.x*.01)+.03*sin(12.7*T+P.y*.013);
float mottling = .92+.08*sin(P.z*.34+3.*sin(P.y*.72+P.x*.45));
return float3(6.3,2.57,.57)*pulse*mottling;
""",3,-400,0,T=node(mat,'Time',-780,-120),P=node(mat,'WorldPosition',-780,130)),'EMISSIVE_COLOR')
    finish(mat,ue.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    instance('LanternGlow',materials+'M_Lantern')


def slash_material_support():
    # Translucent slash effects require the conventional raster path.
    mesh=assets.load_asset(meshes+'VfxSlashArc')
    settings=mesh.get_editor_property('nanite_settings')
    if settings.get_editor_property('enabled'):
        settings.set_editor_property('enabled',False)
        mesh.set_editor_property('nanite_settings',settings)
        save(mesh)


def bind(mesh,mapping=None):
    names=[]
    for i,slot in enumerate(mesh.static_materials):
        key=str(slot.get_editor_property('imported_material_slot_name')).removeprefix('M_')
        if mapping is not None and key not in mapping:
            continue
        name=mapping[key] if mapping else key
        mi=assets.load_asset(materials+'MI_'+name)
        if not mi:
            raise ValueError((mesh,key,name))
        mesh.set_material(i,mi)
        names.append(name)
    if not names:
        raise RuntimeError(f'Missing material slots on {mesh.get_name()}')
    save(mesh)
    return names


def stonework():
    mapping=dict(TerrainPlazaStone='Courtyard',TerrainDirtPath='Trail',TerrainGrass='Meadow',TerrainCliffRock='Cliff',
                 TerrainMossStone='Moss',BossRuneFloor='WetSlate',BossStone='Jet',BossCliff='Cliff',RuinStone='Castle',
                 RuinMoss='Moss',RockBase='Cliff',RockMoss='Moss')
    table=dict(mapping,BossRuneFloor='Pavement',BossStone='Pavement')
    return [(name,bind(assets.load_asset(meshes+name),table if name=='BossTerrain' else mapping)) for name in
            ('StageTerrain','BossTerrain','SanctumPier','EldenWatchtower','EldenMonument','IslandRock','RuinPillar')]


def geometry(name):
    from import_sanctum import import_glb
    mesh=import_glb(name)
    body=mesh.get_editor_property('body_setup')
    if name in ['AmberMaple','BlackPine']:
        # Copy the original trunk capsule, never generate a convex canopy.
        original = 'GoldenTree' if name=='AmberMaple' else 'StylizedTree'
        source=assets.load_asset(meshes+original).get_editor_property('body_setup')
        body.set_editor_property('agg_geom',source.get_editor_property('agg_geom'))
        body.set_editor_property('collision_trace_flag',ue.CollisionTraceFlag.CTF_USE_DEFAULT)
    elif name in ['AbbeyGate','Heartwood','Votive','Belfry']:
        body.set_editor_property('collision_trace_flag',ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    slots=bind(mesh)
    return (name,slots,ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem).get_simple_collision_count(mesh))


if __name__ == '__main__':
    import_surfaces()
    world_material()
    palette()
    inlay()
    lantern()
    drift()
    slash_material_support()
    stonework()
    for name in ('LeafDrift','Sedge','MistRange','AmberMaple','BlackPine','Heartwood','AbbeyGate','Votive','Belfry'):
        ue.log(str(geometry(name)))
