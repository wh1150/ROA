"""Sharpen the existing cosine pulse for line shading; preserve authored WPO."""
import unreal
E=unreal.MaterialEditingLibrary
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield_Reference')
mi=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_Reference')
assert not any(str(p.parameter_info.name)=='Hit_LineSharpness' for p in mi.get_editor_property('scalar_parameter_values')), 'One-time graph migration already applied; tune the MI instead.'
def n(name):
    x=unreal.find_object(None,m.get_path_name()+':'+name);assert x,name;return x
sharp=E.create_material_expression(m,unreal.MaterialExpressionScalarParameter)
sharp.set_editor_properties({'parameter_name':'Hit_LineSharpness','default_value':6,'group':'Hit'})
wave=E.create_material_expression(m,unreal.MaterialExpressionCustom)
wave.set_editor_properties({'desc':'Thin shading from original cosine wave; original deformation unchanged','code':'return pow(saturate(CosinePulse/.75),max(1,Sharpness))*.75*Sphere*Alpha;','output_type':unreal.CustomMaterialOutputType.CMOT_FLOAT1})
inputs={'CosinePulse':n('MaterialExpressionConstantBiasScale_0'),'Sphere':n('MaterialExpressionSphereMask_0'),'Alpha':n('MaterialExpressionCustom_3'),'Sharpness':sharp}
entries=[]
for name in inputs:
    x=unreal.CustomInput();x.set_editor_property('input_name',name);entries.append(x)
wave.set_editor_property('inputs',entries)
for name,x in inputs.items():assert E.connect_material_expressions(x,'',wave,name)
assert E.connect_material_expressions(wave,'',n('MaterialExpressionAdd_12'),'B')
# Presentation color must not be amplified by the geometric Hit_WPO distance.
assert E.connect_material_expressions(wave,'',n('MaterialExpressionMultiply_23'),'B')
E.set_material_instance_scalar_parameter_value(mi,'Hit_LineSharpness',6)
E.set_material_instance_vector_parameter_value(mi,'Color_Hit',unreal.LinearColor(40,6,16,1))
E.recompile_material(m);E.update_material_instance(mi)
for a in (m,mi):assert unreal.EditorAssetLibrary.save_loaded_asset(a,only_if_is_dirty=False)
print('Original SphereMask/cosine drives thin hit shading; WPO retains original wave')
