"""Run once in the Unreal Editor after compiling the guard effect data changes."""

import unreal


guard = unreal.load_asset('/Game/Ter/Item/GuardMotion/DA_GuardMotion_Katana')
# Effective BP_Weapon_Katana1 component values captured before removing the old fields.
effects = {
    'guard_hit_effect': '/Game/Ter/VFX/Combat/Parry/NS_TerParry',
    'perfect_guard_effect': '/Game/Ter/VFX/Combat/Parry/NS_TerPerfectParry',
    'light_perfect_guard_effect': None,
    'guard_break_effect': '/Game/Ter/VFX/Combat/GuardBreak/NS_TerGuardBreak',
}

loaded = {}
for field, path in effects.items():
    guard.get_editor_property(field)
    asset = unreal.load_asset(path) if path else None
    if path and not isinstance(asset, unreal.NiagaraSystem):
        raise RuntimeError('Missing Niagara system: ' + path)
    loaded[field] = asset

for field, asset in loaded.items():
    guard.set_editor_property(field, asset)
if not unreal.EditorAssetLibrary.save_loaded_asset(guard):
    raise RuntimeError('Could not save the guard data asset.')
print('Migrated BP_Weapon_Katana1 guard effects to DA_GuardMotion_Katana.')
