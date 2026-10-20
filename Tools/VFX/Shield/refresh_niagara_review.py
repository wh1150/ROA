import unreal
system=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/NS_TerShield_Reaction')
editors=unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
editors.close_all_editors_for_asset(system)
editors.open_editor_for_assets([system])
print('Reopened Niagara with saved preview-only scale and playback range.')
