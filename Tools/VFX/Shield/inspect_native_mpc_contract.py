import unreal
E=unreal.MaterialEditingLibrary
root='/Game/Ter/VFX/Combat/Shield/'
m=unreal.load_asset(root+'Materials/M_TerShield')
for name in ('used_with_niagara_mesh_particles','used_with_mesh_particles'):
 print(name,m.get_editor_property(name))
for x in unreal.ObjectIterator(unreal.MaterialExpression):
 if x.get_outer()!=m:continue
 if isinstance(x,unreal.MaterialExpressionCollectionParameter):
  print('MPC',x.get_name(),x.get_editor_property('collection').get_path_name(),x.get_editor_property('parameter_name'))
 if isinstance(x,unreal.MaterialExpressionDynamicParameter):
  print('DP',x.get_name(),x.get_editor_property('parameter_index'),x.get_editor_property('default_value'))
print('SphereMask inputs',[x.get_name() if x else None for x in E.get_inputs_for_material_expression(m,unreal.find_object(None,m.get_path_name()+':MaterialExpressionSphereMask_0'))])
