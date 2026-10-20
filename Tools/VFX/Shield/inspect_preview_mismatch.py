import unreal
E=unreal.MaterialEditingLibrary
for suffix in ('','_Reference'):
 mi=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield'+suffix)
 print('MI '+mi.get_path_name())
 print('parent '+str(mi.get_editor_property('parent')))
 for prop in ('preview_mesh','scalar_parameter_values','vector_parameter_values'):
  try:print(prop+' '+str(mi.get_editor_property(prop)))
  except Exception as e:print(str(e))
 s=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/SM_TerShield_Reactive')
 print('Runtime mesh slots '+str(s.get_editor_property('static_materials')))
