import unreal,json
E=unreal.MaterialEditingLibrary
base='/Game/Ter/VFX/Combat/Shield/Materials/'
m=unreal.load_asset(base+'M_TerShield_Reference');mi=unreal.load_asset(base+'MI_TerShield_Reference')
print('SCALARS '+str([(str(x.parameter_info.name),x.parameter_value) for x in mi.get_editor_property('scalar_parameter_values')]))
print('VECTORS '+str([(str(x.parameter_info.name),str(x.parameter_value)) for x in mi.get_editor_property('vector_parameter_values')]))
print('FORMATION '+unreal.find_object(None,m.get_path_name()+':MaterialExpressionCustom_4').get_editor_property('code'))
assert unreal.EditorAssetLibrary.save_loaded_asset(mi)
