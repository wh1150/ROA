import unreal
E=unreal.MaterialEditingLibrary
for suffix in ('','_AuthoredRuntime'):
 m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield'+suffix)
 nodes=[x for x in unreal.ObjectIterator(unreal.MaterialExpression) if x.get_outer()==m]
 print(suffix,'count',len(nodes))
 print([(x.get_name(),x.get_class().get_name()) for x in nodes if 'OneMinus' in x.get_name()])
 for name in ('MaterialExpressionMultiply_24','MaterialExpressionOneMinus_3'):
  n=unreal.find_object(None,m.get_path_name()+':'+name)
  print(name,n)
  if n: print([x.get_name() if x else None for x in E.get_inputs_for_material_expression(m,n)])
