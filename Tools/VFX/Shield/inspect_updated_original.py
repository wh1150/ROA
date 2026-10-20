import unreal
E=unreal.MaterialEditingLibrary
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield')
for x in unreal.ObjectIterator(unreal.MaterialExpression):
 if x.get_outer()!=m:continue
 try:print('PARAM '+x.get_name()+' '+str(x.get_editor_property('parameter_name'))+' '+str(x.get_editor_property('default_value')))
 except:pass
 if isinstance(x,unreal.MaterialExpressionMultiply) or isinstance(x,unreal.MaterialExpressionAdd):
  try:print('LINK '+x.get_name()+' '+str(E.get_material_expression_input_names(x))+' '+str([v.get_name() if v else None for v in E.get_inputs_for_material_expression(m,x)]))
  except Exception as e:print('API '+str(e))
