import unreal
mi=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_Reference')
E=unreal.MaterialEditingLibrary
for name,value in {'Color_Shield':(.6,1.3,1.5),'Color_Line':(2,5,7),'Color_LineMask':(1.5,5,7),'Color_Hit':(.7,1.2,1.5)}.items():
    E.set_material_instance_vector_parameter_value(mi,name,unreal.LinearColor(*value,1))
for name,value in {'ExposureScale':.25,'Hit_Alpha':.18,'Color_Shield_Particle':0,'Fresenel':.6}.items():
    E.set_material_instance_scalar_parameter_value(mi,name,value)
E.update_material_instance(mi)
print('Reference copy tuned to translucent ice-blue; originals not modified')
