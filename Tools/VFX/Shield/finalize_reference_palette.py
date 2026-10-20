import unreal
E=unreal.MaterialEditingLibrary
mi=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_Reference')
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield_Reference')
for name,value in {'Color_Line':(18,8,25),'Color_LineMask':(4,18,30),'Color_Hit':(12,4,8)}.items():
    E.set_material_instance_vector_parameter_value(mi,name,unreal.LinearColor(*value,1))
E.set_material_instance_scalar_parameter_value(mi,'SurfaceOpacity',.35)
E.update_material_instance(mi)
for a in (m,mi):assert unreal.EditorAssetLibrary.save_loaded_asset(a,only_if_is_dirty=False)
print('Saved final 38-minute reference palette and thin-line graph')
