"""Fresh source duplicate; adapt event inputs only, never invent a hit-wave shape."""
import json
from pathlib import Path
import unreal

E = unreal.MaterialEditingLibrary
ROOT = '/Game/Ter/VFX/Combat/Shield/'
folder = Path(__file__).parent
source = unreal.load_asset(ROOT+'Materials/M_TerShield')
destination = ROOT+'Materials/M_TerShield_AuthoredRuntime'
m = unreal.load_asset(destination)
if not m:
    m = unreal.EditorAssetLibrary.duplicate_asset(source.get_path_name(), destination)
assert not any(x.get_outer()==m and str(x.get_editor_property('parameter_name'))=='ShieldAge'
               for x in unreal.ObjectIterator(unreal.MaterialExpressionScalarParameter)), 'Runtime adaptation already performed.'
mi = unreal.load_asset(ROOT+'Materials/MI_TerShield_Reference')
source_mi = unreal.load_asset(ROOT+'Materials/MI_TerShield')
source_nodes = [x for x in unreal.ObjectIterator(unreal.MaterialExpression) if x.get_outer()==source
                and not isinstance(x,unreal.MaterialExpressionComment)]
assert len(source_nodes)==98, 'Reinspect changed source before adapting it.'

def n(name):
    result=unreal.find_object(None,m.get_path_name()+':'+name)
    assert result, name
    return result

def wire(a,b,pin,out=''):
    assert E.connect_material_expressions(a,out,b,pin),(b.get_name(),pin)

def scalar(name,value,group='Event'):
    x=E.create_material_expression(m,unreal.MaterialExpressionScalarParameter)
    x.set_editor_properties({'parameter_name':name,'default_value':value,'group':group})
    return x

def vector(name,value):
    x=E.create_material_expression(m,unreal.MaterialExpressionVectorParameter)
    x.set_editor_properties({'parameter_name':name,'default_value':unreal.LinearColor(*value,1),'group':'Event'})
    return x

def custom(desc,code,inputs,kind=unreal.CustomMaterialOutputType.CMOT_FLOAT1):
    x=E.create_material_expression(m,unreal.MaterialExpressionCustom)
    x.set_editor_properties({'desc':desc,'code':code,'output_type':kind})
    entries=[]
    for name in inputs:
        i=unreal.CustomInput();i.set_editor_property('input_name',name);entries.append(i)
    x.set_editor_property('inputs',entries)
    for name,value in inputs.items():
        node,output=value if isinstance(value,tuple) else (value,'')
        wire(node,x,name,output)
    return x

def mul(a,b):
    x=E.create_material_expression(m,unreal.MaterialExpressionMultiply)
    wire(a,x,'A');wire(b,x,'B');return x

# Exact authored topology/UV0/colors/normals. Only normalize position and append
# fragment pivots / a lossless vertex-R transport channel for Niagara.
b=json.loads((folder/'tile_buffers.json').read_text())
assert len(b['triangles'])==4316 and b['tile_count']==272
b['uv3']=[[c[0]-c[1],c[0]] for c in b['colors']]
for mesh_name,scale in [('SM_TerShield_Reactive',1),('SM_TerShield_ReferencePreview',130)]:
    mesh=unreal.load_asset(ROOT+mesh_name)
    buffers=unreal.GeometryScriptSimpleMeshBuffers()
    buffers.set_editor_properties({
        'vertices':[unreal.Vector(*(v*scale for v in p)) for p in b['vertices']],
        'normals':[unreal.Vector(*p) for p in b['normals']],
        'uv0':[unreal.Vector2D(*p) for p in b['uv0']],
        'uv1':[unreal.Vector2D(*p) for p in b['uv1']],
        'uv2':[unreal.Vector2D(*p) for p in b['uv2']],
        'uv3':[unreal.Vector2D(*p) for p in b['uv3']],
        'vertex_colors':[unreal.LinearColor(*p) for p in b['colors']],
        'triangles':[unreal.IntVector(*p) for p in b['triangles']]})
    dynamic=unreal.DynamicMesh()
    unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(dynamic,buffers)
    _,outcome=unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(
        dynamic,mesh,unreal.GeometryScriptCopyMeshToAssetOptions(),unreal.GeometryScriptMeshWriteLOD())
    assert outcome==unreal.GeometryScriptOutcomePins.SUCCESS
    subsystem=unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    settings=subsystem.get_lod_build_settings(mesh,0)
    settings.set_editor_properties({'recompute_normals':False,'recompute_tangents':False,
                                   'use_full_precision_u_vs':True,'generate_lightmap_u_vs':False})
    subsystem.set_lod_build_settings(mesh,0,settings)
    assert unreal.EditorAssetLibrary.save_loaded_asset(mesh,only_if_is_dirty=False)

original_outputs={p:E.get_material_property_input_node(m,p) for p in (
    unreal.MaterialProperty.MP_EMISSIVE_COLOR,unreal.MaterialProperty.MP_OPACITY,
    unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET,unreal.MaterialProperty.MP_REFRACTION)}
age=scalar('ShieldAge',0);mode=scalar('ShieldMode',0);radius=scalar('ShieldRadius',130)
center=vector('ShieldCenter',(0,0,0));hit=vector('ShieldHitDirection',(1,0,0))
duration=custom('Event duration from MI',
    'return max(.05,Mode<.5 ? Impact : (Mode<1.5 ? Break : Restore));',
    {'Mode':mode,'Impact':scalar('ImpactDuration',.65),'Break':scalar('BreakDuration',1.05),
     'Restore':scalar('RestoreDuration',1.1)})
position=custom('Per-impact position in place of shared MPC position',
    'return Center+normalize(Hit)*Radius;',{'Center':center,'Hit':hit,'Radius':radius},
    unreal.CustomMaterialOutputType.CMOT_FLOAT3)
wire(position,n('MaterialExpressionSphereMask_0'),'B')
phase=custom('Event age drives original Hit_Time',
    'return HitTime+saturate(Age/Duration)*.8;',
    {'HitTime':n('MaterialExpressionScalarParameter_5'),'Age':age,'Duration':duration})
wire(phase,n('MaterialExpressionMultiply_13'),'A')
alpha=custom('Event envelope drives original Hit_Alpha',
    'float t=saturate(Age/Duration); return Mode>1.5 ? 0 : '
    'Strength*smoothstep(0,.025,t)*(1-smoothstep(.35,1,t));',
    {'Age':age,'Duration':duration,'Mode':mode,'Strength':n('MaterialExpressionScalarParameter_6')})
wire(alpha,n('MaterialExpressionMultiply_15'),'B')

# Preserve both authored OneMinus nodes and all downstream math. Transport only
# the input R channel, which Niagara mesh particles can replace with particle color.
uv3=E.create_material_expression(m,unreal.MaterialExpressionTextureCoordinate)
uv3.set_editor_property('coordinate_index',3)
red=custom('Authored vertex R transported through UV3 for Niagara',
           'return Encoded.y;',{'Encoded':uv3})
wire(red,n('MaterialExpressionOneMinus_0'),'None')
wire(red,n('MaterialExpressionOneMinus_3'),'None')

# Formation uses exactly the source DynamicParameter R and source UV0 mask.
# Only restore reverses V to rise bottom-to-top; impact never receives radial UVs.
formation=custom('Restore animates original DynamicParameter R',
    'if(Mode<1.5) return DynamicR; float t=saturate(Age/Duration); '
    'return lerp(1,-2.25,smoothstep(0,.65,t))+(DynamicR+1);',
    {'Mode':mode,'Age':age,'Duration':duration,'DynamicR':n('MaterialExpressionDynamicParameter_2')})
wire(formation,n('MaterialExpressionAdd_4'),'B')
restore_uv=custom('Restore-only bottom-up adapter on original UV0',
    'return Mode>1.5 ? float2(Flow.x,Flow.y+2-4*UV.y) : Flow;',
    {'Mode':mode,'Flow':n('MaterialExpressionAdd_5'),'UV':n('MaterialExpressionTextureCoordinate_3')},
    unreal.CustomMaterialOutputType.CMOT_FLOAT2)
wire(restore_uv,n('MaterialExpressionComponentMask_2'),'None')
uv1=E.create_material_expression(m,unreal.MaterialExpressionTextureCoordinate)
uv1.set_editor_property('coordinate_index',1)
uv2=E.create_material_expression(m,unreal.MaterialExpressionTextureCoordinate)
uv2.set_editor_property('coordinate_index',2)
patch=scalar('Break_Patch',.65,'Break')
scope=custom('Visibility only: original hit shape remains untouched',
    'float t=saturate(Age/Duration); '
    'if(Mode>1.5) return 1-smoothstep(.78,1,t); '
    'if(Mode>.5) return (1-step(Patch,length(normalize(float3(TileXY,TileData.x))-normalize(Hit))))'
    '*(1-smoothstep(.55,.98,t))*smoothstep(0,.02,t); '
    'return saturate(HitMask)*(1-smoothstep(.7,1,t))*smoothstep(0,.025,t);',
    {'Age':age,'Duration':duration,'Mode':mode,'HitMask':n('MaterialExpressionSphereMask_0'),
     'Patch':patch,'TileXY':uv1,'TileData':uv2,'Hit':hit})
gain=scalar('ExposureScale',.035,'Presentation')
opacity_gain=scalar('SurfaceOpacity',.4,'Presentation')
assert E.connect_material_property(mul(mul(original_outputs[unreal.MaterialProperty.MP_EMISSIVE_COLOR],scope),gain),'',unreal.MaterialProperty.MP_EMISSIVE_COLOR)
assert E.connect_material_property(mul(mul(original_outputs[unreal.MaterialProperty.MP_OPACITY],scope),opacity_gain),'',unreal.MaterialProperty.MP_OPACITY)
world=E.create_material_expression(m,unreal.MaterialExpressionWorldPosition)
world.set_editor_property('world_position_shader_offset',unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
values={'Age':age,'Duration':duration,'Mode':mode,'Radius':radius,'Patch':patch,
        'Center':center,'Hit':hit,'WorldPos':world,'TileXY':uv1,'TileZSeed':uv2}
for name,value in [('Break_OutwardSpeed',85),('Break_UpwardSpeed',150),
                   ('Break_SpreadSpeed',45),('Break_Gravity',520),('Break_SpinSpeed',6)]:
    values[name]=scalar(name,value,'Break')
break_motion=custom('Existing fragment motion on authored panels',
                    (folder/'break_impact_motion.hlsl').read_text(),values,
                    unreal.CustomMaterialOutputType.CMOT_FLOAT3)
motion=custom('Break adds rigid motion; original WPO remains intact',
    'return Original+(Mode>.5 && Mode<1.5 ? Fragments : float3(0,0,0));',
    {'Mode':mode,'Original':original_outputs[unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET],
     'Fragments':break_motion},unreal.CustomMaterialOutputType.CMOT_FLOAT3)
assert E.connect_material_property(motion,'',unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
refraction=custom('Limit source refraction to visible reaction',
    'return lerp(1,Original,Scope);',
    {'Original':original_outputs[unreal.MaterialProperty.MP_REFRACTION],'Scope':scope})
assert E.connect_material_property(refraction,'',unreal.MaterialProperty.MP_REFRACTION)
m.set_editor_property('used_with_niagara_mesh_particles',True)
E.recompile_material(m)
E.set_material_instance_parent(mi,m)
E.clear_all_material_instance_parameters(mi)
mi.set_editor_property('scalar_parameter_values',source_mi.get_editor_property('scalar_parameter_values'))
mi.set_editor_property('vector_parameter_values',source_mi.get_editor_property('vector_parameter_values'))
for name,value in {'Hit_Alpha':.5,'Hit_Radius':100,'Hit_WPO':40,
                   'ShieldAge':.2,'ShieldMode':0,'Color_Shield_Particle':0}.items():
    E.set_material_instance_scalar_parameter_value(mi,name,value)
for name,rgb in {'Color_HitLine':(10,.1,.02),'Color_Hit':(.05,5,.8),
                 'Color_Line':(.5,8,3),'Color_LineMask':(0,15,30),
                 'Color_Shield':(.2,.5,1)}.items():
    E.set_material_instance_vector_parameter_value(mi,name,unreal.LinearColor(*rgb,1))
for asset in (m,mi):
    asset.set_editor_property('preview_mesh',unreal.SoftObjectPath(ROOT+'SM_TerShield_ReferencePreview.SM_TerShield_ReferencePreview'))
E.update_material_instance(mi)
for asset in (m,mi):
    assert unreal.EditorAssetLibrary.save_loaded_asset(asset,only_if_is_dirty=False)
print('Fresh 98-node source duplicated. Authored UV0, normals, R and OneMinus_3 preserved. '
      'No radial hit UV, crest sharpening or continuous sphere normals. Runtime MI parent='+m.get_path_name())
