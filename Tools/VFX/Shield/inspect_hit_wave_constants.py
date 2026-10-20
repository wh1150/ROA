import unreal
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield_Reference')
for name,props in {'MaterialExpressionCosine_0':['period'], 'MaterialExpressionMultiply_13':['const_b'], 'MaterialExpressionConstantBiasScale_0':['bias','scale'], 'MaterialExpressionSphereMask_0':['attenuation_radius','hardness_percent']}.items():
 n=unreal.find_object(None,m.get_path_name()+':'+name)
 for prop in props:
  print(name,prop,n.get_editor_property(prop))
E=unreal.MaterialEditingLibrary
n=unreal.find_object(None,m.get_path_name()+':MaterialExpressionSphereMask_0')
print(list(E.get_material_expression_input_names(n)))
for x in E.get_inputs_for_material_expression(m,n):
 print(x.get_name() if x else 'None')
mi=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_Reference')
for name in ('Hit_Radius','Hit_Hardness','Hit_FlowStart','Hit_FlowEnd','Hit_FlowTravelEnd'):
 print(name,E.get_material_instance_scalar_parameter_value(mi,name))
