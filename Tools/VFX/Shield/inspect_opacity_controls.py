import unreal,json
E=unreal.MaterialEditingLibrary;m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield')
seen=set()
def visit(n,depth=0):
 if not n or n.get_name() in seen or depth>7:return
 seen.add(n.get_name());parents=list(E.get_inputs_for_material_expression(m,n));r={'node':n.get_name(),'inputs':[p.get_name() if p else None for p in parents]}
 for prop in ['parameter_name','default_value','const_a','const_b']:
  try:r[prop]=str(n.get_editor_property(prop))
  except Exception:pass
 print(json.dumps(r))
 for p in parents:visit(p,depth+1)
visit(unreal.find_object(None,m.get_path_name()+':MaterialExpressionMultiply_7'))
print('REFRACTION')
visit(unreal.find_object(None,m.get_path_name()+':MaterialExpressionClamp_2'))
