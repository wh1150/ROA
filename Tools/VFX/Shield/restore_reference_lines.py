"""Restore authored impact flow, with the 38-minute reference palette on the copy."""
import unreal
E=unreal.MaterialEditingLibrary
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield_Reference')
mi=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_Reference')
def n(name):
    obj=unreal.find_object(None,m.get_path_name()+':'+name)
    assert obj,name
    return obj
# Formation is for restore. Impacts retain the original Niagara R baseline,
# allowing the authored TX_D_01/vertex-mask line and cosine ripple to remain visible.
n('MaterialExpressionCustom_4').set_editor_property('code','if(Mode<1.5) return DynamicR; float t=saturate(Age/Duration); float form=smoothstep(0,CreateEnd,t); float dissolve=smoothstep(HideStart,1,t); return lerp(lerp(Start,End,form),Start,dissolve)+(DynamicR+1);')
parameters=[]
for i in range(100):
    p=unreal.find_object(None,m.get_path_name()+':MaterialExpressionScalarParameter_%d'%i)
    if p:parameters.append(p)
opacity=next((p for p in parameters if str(p.get_editor_property('parameter_name'))=='SurfaceOpacity'),None)
if opacity is None:
    source=E.get_material_property_input_node(m,unreal.MaterialProperty.MP_OPACITY)
    opacity=E.create_material_expression(m,unreal.MaterialExpressionScalarParameter)
    opacity.set_editor_properties({'parameter_name':'SurfaceOpacity','default_value':.35,'group':'Appearance'})
    multiply=E.create_material_expression(m,unreal.MaterialExpressionMultiply)
    multiply.set_editor_property('desc','Artist opacity gain; authored line and hit masks retained')
    assert E.connect_material_expressions(source,'',multiply,'A')
    assert E.connect_material_expressions(opacity,'',multiply,'B')
    assert E.connect_material_property(multiply,'',unreal.MaterialProperty.MP_OPACITY)
for name,value in {'Color_Shield':(.2,.5,1),'Color_Line':(35,8,60),'Color_LineMask':(3,20,45),'Color_Hit':(10,2,6)}.items():
    E.set_material_instance_vector_parameter_value(mi,name,unreal.LinearColor(*value,1))
for name,value in {'SurfaceOpacity':.35,'ExposureScale':.12,'Fresenel':0,'Hit_Alpha':.5,'Hit_WPO':10,'Ref':.04}.items():
    E.set_material_instance_scalar_parameter_value(mi,name,value)
E.recompile_material(m);E.update_material_instance(mi)
for a in (m,mi):assert unreal.EditorAssetLibrary.save_loaded_asset(a,only_if_is_dirty=False)
print('Impact uses original Dynamic R and original gradient/vertex line + cosine hit. Palette: blue glass, lavender line, pink hit; SurfaceOpacity=.35')
