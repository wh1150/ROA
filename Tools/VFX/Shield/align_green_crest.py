import unreal
E=unreal.MaterialEditingLibrary
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield_Reference')
n=unreal.find_object(None,m.get_path_name()+':MaterialExpressionCustom_2')
n.set_editor_property('code',n.get_editor_property('code').replace('(front+.1)/1.25','(front+.15)*.5/1.25').replace('(front+.07)*.5/1.25','(front+.15)*.5/1.25'))
n.set_editor_property('code',n.get_editor_property('code').replace('(front+.15)*.5/1.25','(front+.15)*.65/1.25'))
E.recompile_material(m)
mi=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_Reference')
E.set_material_instance_vector_parameter_value(mi,'Color_HitLine',unreal.LinearColor(.03,.8,.1,1))
E.update_material_instance(mi)
print('Adjusted original cosine phase to match observed sphere-mask falloff.')

