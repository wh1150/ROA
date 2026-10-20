import unreal
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield_Reference');mi=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_Reference')
for a in (m,mi): print(a.get_name()+' SAVE '+str(unreal.EditorAssetLibrary.save_loaded_asset(a,only_if_is_dirty=False)))
