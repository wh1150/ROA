import unreal
system=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/NS_TerShield_Reaction')
assert unreal.EditorAssetLibrary.save_loaded_asset(system,only_if_is_dirty=False)
print('Saved compiled runtime system and material user parameter')
