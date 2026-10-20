import unreal,json
E=unreal.MaterialEditingLibrary;m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield')
for name in ['MaterialExpressionOneMinus_1','MaterialExpressionClamp_1','MaterialExpressionReroute_1','MaterialExpressionComponentMask_2','MaterialExpressionTextureCoordinate_3','MaterialExpressionAdd_1','MaterialExpressionAdd_4','MaterialExpressionAdd_5','MaterialExpressionMultiply_0']:
 x=unreal.find_object(None,m.get_path_name()+':'+name);r={'node':name,'inputs':[p.get_name() if p else None for p in E.get_inputs_for_material_expression(m,x)]}
 for prop in ['r','g','u_tiling','v_tiling','const_a','const_b']:
  try:r[prop]=str(x.get_editor_property(prop))
  except Exception:pass
 print(json.dumps(r))
