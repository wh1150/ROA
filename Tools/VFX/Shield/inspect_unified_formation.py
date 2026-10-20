import unreal,json
E=unreal.MaterialEditingLibrary
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield')
for name in ['MaterialExpressionDynamicParameter_0','MaterialExpressionDynamicParameter_2','MaterialExpressionAdd_4','MaterialExpressionAdd_5','MaterialExpressionComponentMask_2','MaterialExpressionClamp_0','MaterialExpressionClamp_1','MaterialExpressionSubtract_0','MaterialExpressionPower_2','MaterialExpressionMultiply_11','MaterialExpressionMultiply_12']:
 x=unreal.find_object(None,m.get_path_name()+':'+name)
 report={'name':name,'inputs':[v.get_name() if v else None for v in E.get_inputs_for_material_expression(m,x)]}
 for prop in ['default_value','const_a','const_b','min_default','max_default','const_exponent']:
  try:report[prop]=str(x.get_editor_property(prop))
  except Exception:pass
 print(json.dumps(report))
