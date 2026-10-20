import unreal
E=unreal.MaterialEditingLibrary
mi=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_Reference')
for name,value in {'Hit_WPO':10,'Hit_Radius':50,'Hit_Hardness':.65}.items():
 E.set_material_instance_scalar_parameter_value(mi,name,value)
for name,rgb in {'Color_Hit':(1,.015,.005),'Color_HitLine':(.01,4,.6)}.items():
 E.set_material_instance_vector_parameter_value(mi,name,unreal.LinearColor(*rgb,1))
E.update_material_instance(mi)
print('Source color roles restored: basic red shockwave and green inverted-R seam response; source scalar knobs only.')
