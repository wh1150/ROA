import unreal
for path in ('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield_AuthoredRuntime',
             '/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_Reference',
             '/Game/Ter/VFX/Combat/Shield/NS_TerShield_Reaction'):
 asset=unreal.load_asset(path)
 assert unreal.EditorAssetLibrary.save_loaded_asset(asset,only_if_is_dirty=False),path
 print('Saved '+path)
