"""Author standalone malfunction materials; run inside Unreal Editor."""
import unreal

ROOT = '/Game/Ter/VFX/Reusable/Malfunction'
E = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

def mat(name, blend, lit=False, mesh=False):
    path = ROOT + '/Materials/' + name
    assert not unreal.EditorAssetLibrary.does_asset_exist(path), path
    m = tools.create_asset(name, ROOT + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property('blend_mode', blend)
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_DEFAULT_LIT if lit else unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property('two_sided', True)
    m.set_editor_property('used_with_niagara_mesh_particles' if mesh else 'used_with_niagara_sprites', True)
    return m

def node(m, cls, **props):
    n = E.create_material_expression(m, cls)
    for k,v in props.items(): n.set_editor_property(k,v)
    return n

def connect(a, out, b, pin):
    assert E.connect_material_expressions(a,out,b,pin), (b.get_name(),pin)
def prop(n,out,p):
    assert E.connect_material_property(n,out,p), p
def scalar(m,v): return node(m,unreal.MaterialExpressionConstant,r=v)
def vec(m,v): return node(m,unreal.MaterialExpressionConstant3Vector,constant=unreal.LinearColor(*v,1))
def save(m):
    E.layout_material_expressions(m)
    E.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)

def build():
    m=mat('M_FaultElectricArc',unreal.BlendMode.BLEND_ADDITIVE)
    uv=node(m,unreal.MaterialExpressionTextureCoordinate)
    seed=node(m,unreal.MaterialExpressionParticleRandom)
    age=node(m,unreal.MaterialExpressionParticleRelativeTime)
    h=node(m,unreal.MaterialExpressionCustom,output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    inputs=[]
    for name in ['UV','Seed','Age']:
        i=unreal.CustomInput(); i.set_editor_property('input_name',name); inputs.append(i)
    h.set_editor_property('inputs',inputs)
    h.set_editor_property('code', '''float d=10;
float2 p=UV;
for(int b=0;b<2;b++) {
 for(int j=0;j<12;j++) {
  float x0=(float)j/12, x1=(float)(j+1)/12;
  float r0=frac(sin((j+Seed*131+b*23)*19.17)*43758.5453);
  float r1=frac(sin((j+1+Seed*131+b*23)*19.17)*43758.5453);
  float2 a=float2(x0,0.5+(r0-0.5)*0.40);
  float2 z=float2(x1,0.5+(r1-0.5)*0.40);
  if(b==1) {a.y+=x0*0.4;z.y+=x1*0.4;}
  float2 v=z-a;float t=saturate(dot(p-a,v)/dot(v,v));
  d=min(d,length(p-a-v*t));
 }
}
float core=1-smoothstep(0.004,0.018,d);
float halo=exp(-d*65)*0.22;
return (core+halo)*smoothstep(0,0.08,Age)*(1-smoothstep(0.55,1,Age))*smoothstep(0,0.06,UV.x)*(1-smoothstep(0.94,1,UV.x));''')
    connect(uv,'',h,'UV'); connect(seed,'',h,'Seed'); connect(age,'',h,'Age')
    col=vec(m,(0.6,3.0,8.0)); mul=node(m,unreal.MaterialExpressionMultiply)
    connect(col,'',mul,'A');connect(h,'',mul,'B')
    prop(col,'',unreal.MaterialProperty.MP_EMISSIVE_COLOR); prop(h,'',unreal.MaterialProperty.MP_OPACITY)
    save(m)

    m=mat('M_BlackMachinerySmoke',unreal.BlendMode.BLEND_TRANSLUCENT)
    tex=node(m,unreal.MaterialExpressionParticleSubUV,texture=unreal.load_asset('/Game/GrenadePack/Textures/t_smoke_gravity_2'))
    pc=node(m,unreal.MaterialExpressionParticleColor)
    mul=node(m,unreal.MaterialExpressionMultiply)
    connect(tex,'A',mul,'A');connect(pc,'A',mul,'B')
    depth=node(m,unreal.MaterialExpressionDepthFade,fade_distance_default=16.0)
    gain=node(m,unreal.MaterialExpressionMultiply,const_b=2.0)
    connect(mul,'',gain,'A');connect(gain,'',depth,'Opacity')
    prop(depth,'',unreal.MaterialProperty.MP_OPACITY)
    prop(vec(m,(0.012,0.014,0.017)),'',unreal.MaterialProperty.MP_BASE_COLOR)
    prop(scalar(m,0.98),'',unreal.MaterialProperty.MP_ROUGHNESS)
    save(m)

    m=mat('M_ViscousMachineOil',unreal.BlendMode.BLEND_OPAQUE,True,True)
    prop(vec(m,(0.018,0.009,0.003)),'',unreal.MaterialProperty.MP_BASE_COLOR)
    prop(scalar(m,0.13),'',unreal.MaterialProperty.MP_ROUGHNESS)
    prop(scalar(m,0.65),'',unreal.MaterialProperty.MP_SPECULAR)
    prop(scalar(m,0.0),'',unreal.MaterialProperty.MP_METALLIC)
    save(m)
    print('CREATED 3 reusable malfunction materials')

def build_oil_mesh():
    import math
    from pathlib import Path
    folder=Path(unreal.Paths.project_dir())/'Tools/VFX/Groggy/generated'
    folder.mkdir(parents=True,exist_ok=True)
    lines=['o ViscousOilDrop','s 1']
    rings,segments=20,20
    for j in range(rings+1):
        theta=math.pi*j/rings
        z=math.cos(theta)
        radius=max(0.001,math.sin(theta)*(0.40 if z>0 else 1.0))
        # Rounded, heavy belly and a thin drawn-out neck, in centimeters.
        height=z*(4.0 if z>0 else 1.5)
        for i in range(segments):
            a=2*math.pi*i/segments
            lines.append(f'v {radius*1.35*math.cos(a):.6f} {radius*1.35*math.sin(a):.6f} {height:.6f}')
    for j in range(rings):
        for i in range(segments):
            a=j*segments+i+1;b=j*segments+(i+1)%segments+1
            c=b+segments;d=a+segments
            lines.append(f'f {a} {d} {c} {b}')
    path=folder/'SM_ViscousOilDrop.obj'
    path.write_text('\n'.join(lines),encoding='utf-8')
    task=unreal.AssetImportTask()
    task.set_editor_properties({'filename':str(path),'destination_path':ROOT+'/Meshes','destination_name':'SM_ViscousOilDrop','automated':True,'save':True,'replace_existing':False})
    opts=unreal.FbxImportUI();opts.set_editor_properties({'import_mesh':True,'import_as_skeletal':False,'import_materials':False,'import_textures':False,'mesh_type_to_import':unreal.FBXImportType.FBXIT_STATIC_MESH})
    task.set_editor_property('options',opts)
    tools.import_asset_tasks([task])
    print('OIL MESH',task.get_editor_property('imported_object_paths'))

if __name__=='__main__': build()
