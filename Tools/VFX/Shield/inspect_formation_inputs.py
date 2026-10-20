import unreal
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield_Reference')
for name in ['MaterialExpressionDynamicParameter_0','MaterialExpressionDynamicParameter_2','MaterialExpressionCustom_4','MaterialExpressionCustom_7']:
 n=unreal.find_object(None,m.get_path_name()+':'+name)
 for prop in ['default_value','code','inputs']:
  try:print(name+' '+prop+' '+str(n.get_editor_property(prop)))
  except:pass
mi=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_Reference')
print('PREVIEW '+str(mi.get_editor_property('preview_mesh')))
