"""Reconnect the authored cosine hit branch on the runtime copy only."""
import unreal
from pathlib import Path

E=unreal.MaterialEditingLibrary
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield_Reactive')
def existing(name):
    n=unreal.find_object(None,m.get_path_name()+':'+name)
    assert n,name
    return n
def wire(a,b,pin,out=''):
    assert E.connect_material_expressions(a,out,b,pin),(b.get_name(),pin)
def custom(label,code,kind,inputs):
    n=E.create_material_expression(m,unreal.MaterialExpressionCustom)
    n.set_editor_properties({'desc':label,'code':code,'output_type':kind})
    entries=[]
    for name in inputs:
        i=unreal.CustomInput();i.set_editor_property('input_name',name);entries.append(i)
    n.set_editor_property('inputs',entries)
    for name,src in inputs.items():wire(src,n,name)
    return n
def mul(a,b):
    n=E.create_material_expression(m,unreal.MaterialExpressionMultiply)
    wire(a,n,'A');wire(b,n,'B');return n
def add(a,b):
    n=E.create_material_expression(m,unreal.MaterialExpressionAdd)
    wire(a,n,'A');wire(b,n,'B');return n
age=existing('MaterialExpressionScalarParameter_16')
duration=existing('MaterialExpressionScalarParameter_17')
mode=existing('MaterialExpressionScalarParameter_18')
radius=existing('MaterialExpressionScalarParameter_19')
patch=existing('MaterialExpressionScalarParameter_20')
params={'Age':age,'Duration':duration,'Mode':mode}
float1=unreal.CustomMaterialOutputType.CMOT_FLOAT1
float3=unreal.CustomMaterialOutputType.CMOT_FLOAT3
position=custom('Per-impact position (replaces global MPC)',
    'return Center+normalize(Hit)*Radius;',float3,
    {'Center':existing('MaterialExpressionVectorParameter_7'),'Hit':existing('MaterialExpressionVectorParameter_8'),'Radius':radius})
wire(position,existing('MaterialExpressionSphereMask_0'),'B')
wire(existing('MaterialExpressionWorldPosition_2'),existing('MaterialExpressionSphereMask_0'),'A')
wire(mul(radius,patch),existing('MaterialExpressionSphereMask_0'),'Radius')
phase=custom('Authored hit wave time', 'return saturate(Age/max(Duration,0.01))*0.8;',float1,params)
envelope=custom('Impact-only hit envelope',
    'float t=saturate(Age/max(Duration,0.01)); return (1-step(0.5,Mode))*smoothstep(0,0.025,t)*(1-smoothstep(0.35,1,t));',float1,params)
wire(phase,existing('MaterialExpressionMultiply_13'),'A')
wire(envelope,existing('MaterialExpressionMultiply_15'),'B')
# Preserve the original signed cosine for deformation; scale its authored 100 cm
# amplitude with shield size instead of displacing a small shield by 100 cm.
amplitude=custom('Scale authored Hit_WPO to shield radius','return Amplitude*Radius*0.0012;',float1,
    {'Amplitude':existing('MaterialExpressionScalarParameter_8'),'Radius':radius})
wire(amplitude,existing('MaterialExpressionMultiply_18'),'A')
wave=existing('MaterialExpressionMultiply_15')
# Bevel normals point sideways on this mesh. A continuous spherical normal
# avoids separating duplicated bevel/face vertices during an intact hit.
normal=custom('Continuous shield surface normal','return normalize(WorldPos-Center);',float3,
    {'WorldPos':existing('MaterialExpressionWorldPosition_2'),'Center':existing('MaterialExpressionVectorParameter_7')})
motion=existing('MaterialExpressionCustom_4')
motion.set_editor_property('code',(Path(__file__).parent/'tile_motion.hlsl').read_text())
authored_motion=mul(normal,existing('MaterialExpressionMultiply_18'))
assert E.connect_material_property(add(motion,authored_motion),'',unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
# The authored Color_Hit belongs to the wave, not to displacement amplitude.
wire(wave,existing('MaterialExpressionMultiply_23'),'B')
mask=existing('MaterialExpressionCustom_3')
mask.set_editor_property('code',(Path(__file__).parent/'reaction_mask.hlsl').read_text())
glow=E.get_material_property_input_node(m,unreal.MaterialProperty.MP_EMISSIVE_COLOR)
hit_glow=custom('Authored hit color on spreading wave',
    'return Color*max(0,Wave)*2.0;',float3,
    {'Color':existing('MaterialExpressionVectorParameter_2'),'Wave':wave})
assert E.connect_material_property(add(glow,hit_glow),'',unreal.MaterialProperty.MP_EMISSIVE_COLOR)
opacity=custom('Spreading hit mask over the local shell',
    'return saturate(Base*(Mode<0.5 ? 0.32 : 0.82)+max(0,Wave)*0.9);',float1,{'Base':mask,'Wave':wave,'Mode':mode})
assert E.connect_material_property(opacity,'',unreal.MaterialProperty.MP_OPACITY)
E.layout_material_expressions(m)
E.recompile_material(m)
assert unreal.EditorAssetLibrary.save_loaded_asset(m,only_if_is_dirty=False)
print('Authored SphereMask/Cosine/Hit_Alpha/Hit_WPO connected to runtime outputs')
