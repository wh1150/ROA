"""Start from restored originals. Preserve their surface/formation output graphs."""
import unreal,json
from pathlib import Path
root=Path(__file__).parent
E=unreal.MaterialEditingLibrary
folder='/Game/Ter/VFX/Combat/Shield/Materials/'
source=unreal.load_asset(folder+'M_TerShield')
m=unreal.load_asset(folder+'M_TerShield_Reference')
if not m:m=unreal.EditorAssetLibrary.duplicate_asset(folder+'M_TerShield',folder+'M_TerShield_Reference')
mi=unreal.load_asset(folder+'MI_TerShield_Reference')
if not mi:mi=unreal.EditorAssetLibrary.duplicate_asset(folder+'MI_TerShield',folder+'MI_TerShield_Reference')
E.set_material_instance_parent(mi,m)
data=json.loads((root.parents[2]/'Intermediate/NarshaMCP/large_outputs/v1_7a078bb7dc52ca8c34c530e111b2473d20857055d36a8a47a8b3c88663f91903.json').read_text(encoding='utf8'))
nodes={}
for item in data['nodes']:
    n=unreal.find_object(None,m.get_path_name()+':'+item['name'])
    assert n,item['name']
    nodes[item['name']]=n
def existing(name):
    return nodes[name]
def wire(a,b,pin,out=''):
    ok=E.connect_material_expressions(a,out,b,pin)
    if not ok:
        names=E.get_material_expression_input_names(b)
        if len(names)==1:ok=E.connect_material_expressions(a,out,b,names[0])
        elif pin=='Input' and 'None' in names:ok=E.connect_material_expressions(a,out,b,'None')
        elif pin=='Coordinates':ok=E.connect_material_expressions(a,out,b,'UVs')
        elif pin=='Hardness':ok=E.connect_material_expressions(a,out,b,'HardnessPercent')
        elif pin=='Exponent':ok=E.connect_material_expressions(a,out,b,'Exp')
    assert ok,(b.get_name(),pin,list(E.get_material_expression_input_names(b)))
def scalar(name,value,group='Reaction'):
    n=E.create_material_expression(m,unreal.MaterialExpressionScalarParameter)
    n.set_editor_properties({'parameter_name':name,'default_value':value,'group':group});return n
def vector(name,xyz):
    n=E.create_material_expression(m,unreal.MaterialExpressionVectorParameter)
    n.set_editor_properties({'parameter_name':name,'default_value':unreal.LinearColor(*xyz,1),'group':'Runtime'});return n
def custom(desc,code,values,kind=unreal.CustomMaterialOutputType.CMOT_FLOAT1):
    n=E.create_material_expression(m,unreal.MaterialExpressionCustom)
    n.set_editor_properties({'desc':desc,'code':code,'output_type':kind})
    entries=[]
    for name in values:
        i=unreal.CustomInput();i.set_editor_property('input_name',name);entries.append(i)
    n.set_editor_property('inputs',entries)
    for name,value in values.items():
        if isinstance(value,tuple):wire(value[0],n,name,value[1])
        else:wire(value,n,name)
    return n
def multiply(a,b):
    n=E.create_material_expression(m,unreal.MaterialExpressionMultiply);wire(a,n,'A');wire(b,n,'B');return n
outputs={p:(E.get_material_property_input_node(m,p),E.get_material_property_input_node_output_name(m,p)) for p in (
    unreal.MaterialProperty.MP_EMISSIVE_COLOR,unreal.MaterialProperty.MP_OPACITY,
    unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET,unreal.MaterialProperty.MP_REFRACTION)}
age=scalar('ShieldAge',0,'Runtime');mode=scalar('ShieldMode',0,'Runtime')
radius=scalar('ShieldRadius',130)
center=vector('ShieldCenter',(0,0,0));hit=vector('ShieldHitDirection',(1,0,0))
duration=custom('Event timing selected from MI','return max(.05,Mode<.5 ? Impact : (Mode<1.5 ? Break : Restore));',
    {'Mode':mode,'Impact':scalar('ImpactDuration',.55),'Break':scalar('BreakDuration',1.05),'Restore':scalar('RestoreDuration',1.1)})
world=E.create_material_expression(m,unreal.MaterialExpressionWorldPosition)
world.set_editor_property('world_position_shader_offset',unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
hitpos=custom('Per-impact center replacing global MPC','return Center+normalize(Hit)*Radius;',
    {'Center':center,'Hit':hit,'Radius':radius},unreal.CustomMaterialOutputType.CMOT_FLOAT3)
wire(hitpos,existing('MaterialExpressionSphereMask_0'),'B');wire(world,existing('MaterialExpressionSphereMask_0'),'A')
phase=custom('Drive original Hit_Time from event age','return saturate(Age/Duration)*.8;',{'Age':age,'Duration':duration})
wire(phase,existing('MaterialExpressionMultiply_13'),'A')
alpha=custom('Drive original Hit_Alpha envelope',
    'float t=saturate(Age/Duration); float gate=Mode<.5 ? (1-smoothstep(.35,1,t)) : (Mode<1.5 ? (1-smoothstep(0,.2,t)) : 0); return Strength*gate*smoothstep(0,.025,t);',
    {'Age':age,'Duration':duration,'Mode':mode,'Strength':existing('MaterialExpressionScalarParameter_6')})
wire(alpha,existing('MaterialExpressionMultiply_15'),'B')

# Original DynamicParameter R drives Add_4 -> formation boundary -> color,
# opacity, and formation WPO. Animate that same input for restoration.
formation=custom('Animate original DynamicParameter R creation/dissolve',
    'if(Mode<1.5) return DynamicR; float t=saturate(Age/Duration); float form=smoothstep(0,CreateEnd,t); float dissolve=smoothstep(HideStart,1,t); return lerp(lerp(Start,End,form),Start,dissolve)+(DynamicR+1);',
    {'DynamicR':(existing('MaterialExpressionDynamicParameter_2'),''),
     'Mode':mode,'Age':age,'Duration':duration,'Start':scalar('Restore_MaskStart',1,'Restore'),
     'End':scalar('Restore_MaskEnd',-2.25,'Restore'),'CreateEnd':scalar('Restore_CreateEnd',.65,'Restore'),'HideStart':scalar('Restore_HideStart',.78,'Restore')})
# Output names on DynamicParameter are user-label dependent; use actual names.
dynamic=existing('MaterialExpressionDynamicParameter_2')
wire(dynamic,formation,'DynamicR')
wire(formation,existing('MaterialExpressionAdd_4'),'B')

uv1=E.create_material_expression(m,unreal.MaterialExpressionTextureCoordinate);uv1.set_editor_property('coordinate_index',1)
uv2=E.create_material_expression(m,unreal.MaterialExpressionTextureCoordinate);uv2.set_editor_property('coordinate_index',2)
uv3=E.create_material_expression(m,unreal.MaterialExpressionTextureCoordinate);uv3.set_editor_property('coordinate_index',3)
# Niagara substitutes particle color for VertexColor on mesh particles. UV3.y
# preserves the source's mesh-red channel; the original OneMinus/texture branch stays intact.
meshred=custom('Read original mesh vertex-red channel','return Channels.y;',{'Channels':uv3})
wire(meshred,existing('MaterialExpressionOneMinus_0'),'Input')
patch=custom('Break patch in normalized mesh coordinates','return clamp(BreakRadius/max(Radius,30),.1,1);',
    {'BreakRadius':scalar('Break_Radius',84.5,'Break'),'Radius':radius})
scope=custom('Only local hit/break visibility; restore uses original formation mask',
    'float t=saturate(Age/Duration); if(Mode>1.5) return 1; if(Mode>.5) return (1-step(BreakPatch,length(normalize(float3(TileXY,TileData.x))-normalize(Hit))))*(1-smoothstep(.55,.98,t))*smoothstep(0,.02,t); float d=length(WorldPos-(Center+normalize(Hit)*Radius)); float reach=HitRadius*lerp(.55,1,smoothstep(0,.35,t)); return (1-smoothstep(reach*.65,reach,d))*(1-smoothstep(.55,1,t))*smoothstep(0,.03,t);',
    {'Age':age,'Duration':duration,'Mode':mode,'BreakPatch':patch,'TileXY':uv1,'TileData':uv2,
     'Hit':hit,'WorldPos':world,'Center':center,'Radius':radius,'HitRadius':existing('MaterialExpressionScalarParameter_3')})
exposure=scalar('ExposureScale',.03)
emissive=multiply(multiply(outputs[unreal.MaterialProperty.MP_EMISSIVE_COLOR][0],scope),exposure)
opacity=multiply(outputs[unreal.MaterialProperty.MP_OPACITY][0],scope)
E.connect_material_property(emissive,'',unreal.MaterialProperty.MP_EMISSIVE_COLOR)
E.connect_material_property(opacity,'',unreal.MaterialProperty.MP_OPACITY)
motion_values={'Age':age,'Duration':duration,'Mode':mode,'Radius':radius,'Patch':patch,'Center':center,'Hit':hit,'WorldPos':world,'TileXY':uv1,'TileZSeed':uv2}
for name,value in [('Break_OutwardSpeed',85),('Break_UpwardSpeed',150),('Break_SpreadSpeed',45),('Break_Gravity',520),('Break_SpinSpeed',6)]:
    motion_values[name]=scalar(name,value,'Break')
break_motion=custom('Impact-weighted upward break impulse',(root/'break_impact_motion.hlsl').read_text(),motion_values,unreal.CustomMaterialOutputType.CMOT_FLOAT3)
motion=custom('Use original hit/formation WPO except rigid broken tiles',
    'return (Mode>.5 && Mode<1.5) ? BreakMotion : OriginalMotion;',
    {'Mode':mode,'BreakMotion':break_motion,'OriginalMotion':outputs[unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET][0]},unreal.CustomMaterialOutputType.CMOT_FLOAT3)
E.connect_material_property(motion,'',unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
refraction=custom('Keep original refraction only inside visible reaction',
    'return lerp(1,OriginalRef,Scope);',{'OriginalRef':outputs[unreal.MaterialProperty.MP_REFRACTION][0],'Scope':scope})
E.connect_material_property(refraction,'',unreal.MaterialProperty.MP_REFRACTION)
m.set_editor_property('used_with_niagara_mesh_particles',True)
for name,value in {'Hit_Alpha':.35,'Hit_WPO':12,'Hit_Radius':82,'Ref':.08}.items():E.set_material_instance_scalar_parameter_value(mi,name,value)
E.layout_material_expressions(m);E.recompile_material(m);E.update_material_instance(mi)
for a in (m,mi):assert unreal.EditorAssetLibrary.save_loaded_asset(a,only_if_is_dirty=False)
print('New gameplay copy retains original emissive/opacity and DynamicParameter formation branches')

