"""Presentation values only; leave original shader shape and normal math intact."""
import unreal
E=unreal.MaterialEditingLibrary
mi=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_Reference')
E.set_material_instance_scalar_parameter_value(mi,'Hit_WPO',25)
for name,rgb in {'Color_HitLine':(25,.1,.02),'Color_Hit':(.02,1.5,.2),
                 'Color_Line':(.5,3,2)}.items():
 E.set_material_instance_vector_parameter_value(mi,name,unreal.LinearColor(*rgb,1))
E.update_material_instance(mi)
print('MI-only tuning: red gap reaction, softer green adjacent surface, authored WPO amplitude 25.')
